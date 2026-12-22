/**
 * Восстанавливает ободы тел вращения по плоским крышкам BSP.
 * Неполные стыки и вырезы для ручек сохраняются прямыми.
 */
#include "brush_rims.hpp"
namespace rse::skin::brush {
namespace {
using XY=std::pair<float,float>;
using Segment=std::pair<XY,XY>;
using Arcs=std::map<Segment,Vec>;
XY xy(Vec p){return {p.x,p.y};}
Segment key(Vec p,Vec q){return {xy(p),xy(q)};}
Polygon clean(Polygon p) {
    for(size_t i=p.size();i-- && p.size()>3;) {
        auto a=p[(i+p.size()-1)%p.size()],b=p[i],c=p[(i+1)%p.size()];
        if(dot(unit(b-a),unit(c-b))>.99998f)p.erase(p.begin()+i);
    }
    return p;
}
void detect(const Polygon& p,Arcs& arcs) {
    if(p.size()<5 || p.size()>20)return;
    Vec center{};
    for(auto v:p) {
        if(std::abs(v.z-p.front().z)>.01f)return;
        center=center+v;
    }
    center=center*(1.f/float(p.size()));
    float r=0;
    for(auto v:p)r+=length(v-center);
    r/=float(p.size());
    if(r<1 || r>80)return;
    for(size_t i=0;i<p.size();++i) {
        auto a=p[i]-center,b=p[(i+1)%p.size()]-center;
        if(std::abs(length(a)-r)>.19f*r || dot(unit(a),unit(b))<-.14f ||
           length(a-b)<r*3.6f/float(p.size()))return;
    }
    for(size_t i=0;i<p.size();++i) {
        auto a=p[i],b=p[(i+1)%p.size()];
        arcs.try_emplace(key(a,b),center);
        arcs.try_emplace(key(b,a),center);
    }
}
constexpr int steps=4;
Vec interpolate(Vec a,Vec b,Vec center,int k){
    if(!k)return a;
    if(k==steps)return b;
    center.z=a.z;
    float t=float(k)/steps;
    Vec delta=(a-center)*(1-t)+(b-center)*t;
    return center+unit(delta)*(length(a-center)*(1-t)+length(b-center)*t);
}
std::vector<Polygon> split(const Polygon& p,const Arcs& arcs) {
    std::vector<unsigned> matched;
    for(unsigned i=0;i<p.size();++i) {
        auto a=p[i],b=p[(i+1)%p.size()];
        if(a.z==b.z && arcs.contains(key(a,b)))matched.push_back(i);
    }
    if(matched.empty())return {};
    std::vector<Polygon> result;
    if(p.size()==4 && matched.size()==2 && matched[1]==matched[0]+2) {
        auto j=matched[0];
        Vec a=p[j],b=p[j+1],c=p[(j+2)%4],d=p[(j+3)%4];
        auto top=arcs.at(key(a,b)),bottom=arcs.at(key(d,c));
        for(int i=0;i<steps;++i)
            result.push_back({interpolate(a,b,top,i),interpolate(a,b,top,i+1),
                              interpolate(d,c,bottom,i+1),interpolate(d,c,bottom,i)});
    } else if(matched.size()==1 && p.size()==3) {
        auto j=matched.front();
        Vec a=p[j],b=p[(j+1)%3],c=p[(j+2)%3];
        auto center=arcs.at(key(a,b));
        for(int i=0;i<steps;++i)
            result.push_back({interpolate(a,b,center,i),interpolate(a,b,center,i+1),c});
    } else {
        Polygon cap;
        for(unsigned i=0;i<p.size();++i){
            auto a=p[i],b=p[(i+1)%p.size()];
            cap.push_back(a);
            if(std::find(matched.begin(),matched.end(),i)==matched.end())continue;
            for(int j=1;j<steps;++j)cap.push_back(interpolate(a,b,arcs.at(key(a,b)),j));
        }
        // Веер сохраняет общий контур и ограничивает число рёбер одной грани.
        Vec center{};
        for(auto v:p)center=center+v;
        center=center*(1.f/float(p.size()));
        for(size_t i=0;i<cap.size();++i)result.push_back({center,cap[i],cap[(i+1)%cap.size()]});
    }
    return result;
}

}
static std::vector<std::vector<Polygon>> horizontal(const std::vector<Polygon>& faces){
    Arcs arcs;
    std::vector<Polygon> cleaned;
    for(auto& f:faces){
        cleaned.push_back(clean(f));
        detect(cleaned.back(),arcs);
    }
    // Продлеваем профиль через фаски на соседние уровни с тем же центром.
    for(int step=0;step<3;++step)for(auto& p:cleaned)if(p.size()==4)
        for(int j=0;j<4;++j) {
            Vec a=p[j],b=p[(j+1)%4],c=p[(j+2)%4],d=p[(j+3)%4];
            if(!arcs.contains(key(a,b)) || a.z!=b.z || c.z!=d.z || c.z==a.z)continue;
            auto center=arcs.at(key(a,b));center.z=c.z;
            auto u=a,v=b;u.z=v.z=c.z;
            if(dot(unit(u-center),unit(d-center))<.96f || dot(unit(v-center),unit(c-center))<.96f)continue;
            arcs.try_emplace(key(c,d),center);arcs.try_emplace(key(d,c),center);
        }
    // На стыке двух разных кистей торцы часто слегка расходятся.
    // Оставляем хорду на такой границе, чтобы дуга не открывала щель.
    using Point=std::array<float,3>;
    std::map<std::pair<Point,Point>,int> incidence;
    auto edge=[](Vec a,Vec b){return std::pair{Point{a.x,a.y,a.z},Point{b.x,b.y,b.z}};};
    for(auto& p:cleaned)for(size_t i=0;i<p.size();++i)
        ++incidence[edge(p[i],p[(i+1)%p.size()])];
    std::vector<std::vector<Polygon>> result;
    for(auto& p:cleaned) {
        auto pieces=split(p,arcs);
        if(!pieces.empty()){
            auto n=unit(cross(p[1]-p[0],p[2]-p[0]));
            for(auto& q:pieces)if(dot(n,unit(cross(q[1]-q[0],q[2]-q[0])))<.35f){
                pieces.clear();
                break;
            }
        }
        if(!pieces.empty())for(size_t i=0;i<p.size();++i) {
            auto a=p[i],b=p[(i+1)%p.size()];
            if(a.z!=b.z || !arcs.contains(key(a,b)) || incidence.contains(edge(b,a)))continue;
            auto center=arcs.at(key(a,b));
            if(std::abs(a.z-p[0].z)<.001f && std::abs(a.z-p[1].z)<.001f &&
               std::abs(a.z-p[2].z)<.001f)continue;
            for(int j=1;j<steps;++j)
                pieces.push_back({a,interpolate(a,b,center,j+1),interpolate(a,b,center,j)});
        }
        result.push_back(std::move(pieces));
    }
    return result;
}
std::vector<std::vector<Polygon>> roundBrush(const std::vector<Polygon>& faces) {
    auto local=faces;
    std::vector<std::vector<Polygon>> result(faces.size());
    for(int axis=0;axis<3;++axis){
        auto rotated=horizontal(local);
        for(size_t i=0;i<faces.size();++i) {
            if(rotated[i].empty() || !result[i].empty())continue;
            for(auto& poly:rotated[i])for(auto& v:poly)
                for(int j=0;j<axis;++j)v={v.z,v.x,v.y};
            result[i]=std::move(rotated[i]);
        }
        for(auto& poly:local)for(auto& v:poly)v={v.y,v.z,v.x};
    }
    return result;
}
}
