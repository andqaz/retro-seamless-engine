/**
 * Независимое от формата сглаживание в пространстве костей.
 * Фиксирует границы, швы и переходы весов. Деформация вычисляется один раз.
 * Плотный режим передаёт совместимые рёбра в refine.cpp.
 */
#include "catalog.hpp"
#include <set>

namespace rse::skin {
namespace {
Vec areaOf(const Tri& t,const std::vector<Vec>& p) {
    return cross(p[t[1]]-p[t[0]],p[t[2]]-p[t[0]]);
}
bool stable(Vec a,Vec b) {
    const float d=dot(a,b);
    return d>.13f*dot(a,a) && d>.58f*length(a)*length(b);
}
}

Result smooth(const Surface& src,size_t budget) {
    if(qualityLevel==1)budget=0;
    else if(qualityLevel==2)budget=std::min(budget,src.faces.size()/16);
    const auto n=src.points.size();
    check(n && n<=100000 && src.weights.size()==n && src.faces.size()<=200000);
    std::map<Edge,std::vector<Side>> links;
    std::vector<std::set<unsigned>> ring(n);
    std::vector<Vec> normal(n);
    std::vector<bool> lock(n);
    for(auto p:src.points) check(length(p)<1e6f);
    for(unsigned i=0;i<src.faces.size();++i) {
        const auto& f=src.faces[i];
        for(auto j:f) check(j<n);
        auto v=unit(areaOf(f,src.points));
        for(unsigned j=0;j<3;++j) {
            auto a=f[j],b=f[(j+1)%3];
            links[std::minmax(a,b)].push_back({i,j});
            if(qualityLevel!=4 || (src.weights[f[0]]==src.weights[f[1]] && src.weights[f[1]]==src.weights[f[2]]))
                normal[a]=normal[a]+v;
            ring[a].insert(b);
            ring[b].insert(a);
        }
    }
    for(auto& v:normal) v=unit(v);
    auto arcs=qualityLevel==4 && budget?roundEdges(src):std::map<Edge,Vec>{};
    std::vector<bool> onRim(n);
    for(auto& [edge,point]:arcs)onRim[edge.first]=onRim[edge.second]=true;
    std::vector<std::pair<Edge,std::array<Side,2>>> interior;
    for(auto& [edge,sides]:links) {
        const auto [a,b]=edge;
        bool valid=a!=b && sides.size()==2 && src.weights[a]==src.weights[b];
        const bool arc=arcs.contains(edge);
        if(arc)lock[a]=lock[b]=true;
        if(valid) {
            auto x=sides[0],y=sides[1];
            const auto& f=src.faces[x.face];
            const auto& g=src.faces[y.face];
            for(auto j:f) valid=valid && src.weights[j]==src.weights[a];
            for(auto j:g) valid=valid && src.weights[j]==src.weights[a];
            valid=valid && x.face!=y.face && f[x.slot]!=g[y.slot] &&
                (arc || dot(unit(areaOf(f,src.points)),unit(areaOf(g,src.points)))>.28f);
        }
        if(arc && sides.size()==1 && src.weights[src.faces[sides[0].face][(sides[0].slot+2)%3]]==src.weights[a]) {
            interior.push_back({edge,{sides[0],sides[0]}});
            continue;
        }
        if(valid) interior.push_back({edge,{sides[0],sides[1]}});
        else lock[a]=lock[b]=true;
    }
    Result out;
    auto& dst=out.mesh;
    dst.points=src.points;
    dst.weights=src.weights;
    for(unsigned i=0;i<n;++i) {
        if(lock[i] || ring[i].size()<3) continue;
        Vec sum{};
        float distance=1e6f;
        for(auto j:ring[i]) {
            auto d=src.points[j]-src.points[i];
            distance=std::min(distance,length(d));
            sum=sum+d;
        }
        // Коррекция преимущественно по нормали не растягивает UV вдоль поверхности.
        Vec delta=(normal[i]*(.85f*dot(normal[i],sum))+sum*.15f)*(.26f/float(ring[i].size()));
        dst.points[i]=src.points[i]+delta*std::min(1.f,.18f*distance/std::max(1e-10f,length(delta)));
    }
    bool retry;
    do {
        retry=false;
        for(auto f:src.faces) {
            auto old=areaOf(f,src.points);
            if(length(old)>1e-12f && stable(old,areaOf(f,dst.points))) continue;
            for(auto i:f) if(length(dst.points[i]-src.points[i])>0) {
                dst.points[i]=src.points[i];
                retry=true;
            }
        }
    } while(retry);
    for(unsigned i=0;i<n;++i) out.moved+=length(dst.points[i]-src.points[i])>0;
    std::vector<SplitEdge> candidates;
    if(budget) for(auto [edge,sides]:interior) {
        auto [a,b]=edge;
        if(auto it=arcs.find(edge);it!=arcs.end()) {
            candidates.push_back({edge,sides[0],sides[1],it->second,1e7f});
            continue;
        }
        if(onRim[a] || onRim[b]) {
            candidates.push_back({edge,sides[0],sides[1],(dst.points[a]+dst.points[b])*.5f,0});
            continue;
        }
        if(dot(normal[a],normal[b])<.1f) continue;
        auto p=midpoint({dst.points[a],normal[a]},{dst.points[b],normal[b]}).point;
        float gain=length(p-(dst.points[a]+dst.points[b])*.5f);
        if(qualityLevel==4 || gain>1e-6f)candidates.push_back({edge,sides[0],sides[1],p,gain});
    }
    std::stable_sort(candidates.begin(),candidates.end(),[](auto& a,auto& b){return a.gain>b.gain;});
    if(qualityLevel==4 && budget) {
        refine(src,out,candidates,budget);
        for(size_t i=0;i<out.edges.size();++i) {
            auto [a,b]=out.edges[i];
            out.moved+=length(dst.points[n+i]-(dst.points[a]+dst.points[b])*.5f)>1e-5f;
        }
        return out;
    }
    std::map<unsigned,std::pair<unsigned,unsigned>> cuts;
    for(const auto& c:candidates) {
        if(out.edges.size()>=budget) break;
        if(cuts.contains(c.first.face)||cuts.contains(c.second.face)) continue;
        bool safe=true;
        for(auto s:{c.first,c.second}) {
            auto f=src.faces[s.face];
            auto a=dst.points[f[s.slot]],b=dst.points[f[(s.slot+1)%3]],d=dst.points[f[(s.slot+2)%3]];
            auto old=areaOf(f,src.points);
            safe=safe && stable(old,cross(c.point-a,d-a)) && stable(old,cross(b-c.point,d-c.point));
        }
        if(!safe) continue;
        for(auto s:{c.first,c.second})cuts[s.face]={s.slot,unsigned(dst.points.size())};
        dst.points.push_back(c.point);
        dst.weights.push_back(src.weights[c.edge.first]);
        out.edges.push_back(c.edge);
    }
    for(unsigned i=0;i<src.faces.size();++i) {
        auto f=src.faces[i];
        out.parent.push_back(i);
        if(!cuts.contains(i)) {dst.faces.push_back(f);continue;}
        auto [j,m]=cuts.at(i);
        dst.faces.push_back({f[j],m,f[(j+2)%3]});
        dst.faces.push_back({m,f[(j+1)%3],f[(j+2)%3]});
        out.parent.push_back(i);
    }
    return out;
}
}
