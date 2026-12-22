/**
 * Уточнение статических поверхностей в единицах исходной модели.
 * Строит дуги по касательным плоскостям, оставляет открытые швы и углы
 * неподвижными и передаёт выбранные точки в общий валидатор разбиения.
 */
#include "skin.hpp"

namespace rse::skin {
namespace {
struct CornerNormal { Vec normal; float angle; };
using Fan=std::vector<CornerNormal>;

// Угол в вершине задаёт вес плоскости независимо от диагонали на плоской грани.
Vec tangentNormal(const Fan& fan,Vec axis) {
    Vec sum{};
    for(auto [normal,angle]:fan)
        if(dot(normal,axis)>.56f)sum=sum+normal*angle;
    return unit(sum);
}

Vec arcPoint(Vec a,Vec b,Vec na,Vec nb,float limit) {
    Vec edge=b-a,center=(a+b)*.5f;
    if(dot(na,nb)<.23f || dot(na,nb)>.99999f)return center;
    const float x=dot(edge,na),y=dot(edge,nb);
    // При одинаковом уклоне с двух сторон это сдвиг поверхности, а не дуга.
    if(x*y>0)return center;
    const float cosine=std::sqrt(std::clamp((1.f+dot(na,nb))*.5f,0.f,1.f));
    const float height=(y-x)/(4.f*(1.f+cosine));
    return center+unit(na+nb)*std::clamp(height,-limit,limit);
}
}

Result curved(const Surface& src,size_t budget) {
    Result out;
    out.mesh.points=src.points;
    out.mesh.weights=src.weights;
    std::vector<Fan> fans(src.points.size());
    std::vector<Vec> normals;
    std::map<Edge,std::vector<Side>> links;
    for(auto p:src.points)check(length(p)<1e6f);
    for(unsigned i=0;i<src.faces.size();++i) {
        auto f=src.faces[i];
        for(auto v:f)check(v<src.points.size());
        auto n=unit(cross(src.points[f[1]]-src.points[f[0]],src.points[f[2]]-src.points[f[0]]));
        normals.push_back(n);
        for(unsigned k=0;k<3;++k) {
            auto a=f[k],b=f[(k+1)%3],c=f[(k+2)%3];
            auto u=unit(src.points[b]-src.points[a]),v=unit(src.points[c]-src.points[a]);
            fans[a].push_back({n,std::acos(std::clamp(dot(u,v),-1.f,1.f))});
            links[std::minmax(a,b)].push_back({i,k});
        }
    }
    auto arcs=roundEdges(src);
    std::vector<bool> onRim(src.points.size());
    for(auto& [edge,point]:arcs)onRim[edge.first]=onRim[edge.second]=true;
    std::vector<SplitEdge> candidates;
    for(auto& [edge,sides]:links) {
        if(auto it=arcs.find(edge);it!=arcs.end() && sides.size()<=2) {
            candidates.push_back({edge,sides.front(),sides.back(),it->second,1e7f});
            continue;
        }
        if(sides.size()!=2)continue;
        auto s=sides[0],t=sides[1];
        auto [a,b]=edge;
        if(a==b || s.face==t.face || src.faces[s.face][s.slot]==src.faces[t.face][t.slot])continue;
        auto left=normals[s.face],right=normals[t.face];
        if(dot(left,right)<.32f || fans[a].size()>64 || fans[b].size()>64)continue;
        const auto axis=unit(left+right);
        const auto pa=src.points[a],pb=src.points[b];
        const float span=length(pb-pa);
        if(span<1e-6f)continue;
        float limit=.13f*span;
        for(auto side:sides) {
            auto other=src.points[src.faces[side.face][(side.slot+2)%3]];
            limit=std::min(limit,.24f*length(cross(pb-pa,other-pa))/span);
        }
        auto point=arcPoint(pa,pb,tangentNormal(fans[a],axis),tangentNormal(fans[b],axis),limit);
        if(onRim[a] || onRim[b])point=(pa+pb)*.5f;
        const float gain=length(point-(pa+pb)*.5f);
        candidates.push_back({edge,s,t,point,gain});
    }
    std::stable_sort(candidates.begin(),candidates.end(),[](auto& a,auto& b){return a.gain>b.gain;});
    refine(src,out,candidates,budget);
    for(size_t i=0;i<out.edges.size();++i) {
        auto [a,b]=out.edges[i];
        auto mid=(src.points[a]+src.points[b])*.5f;
        if(length(out.mesh.points[src.points.size()+i]-mid)>1e-5f)++out.moved;
    }
    return out;
}
}
