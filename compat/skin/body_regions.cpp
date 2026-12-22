/**
 * Геометрическая сегментация органических моделей в позе привязки.
 * Использует пропорции оболочек и распределение костей, без имён частей.
 * Вызывается после общей реконструкции и до проверки всех поз Studio.
 */
#include "object_profile.hpp"
#include "surface_fairing.hpp"
#include <cmath>
#include <limits>
#include <set>

namespace rse::skin {
namespace {
enum class Region { Protected, Head, Core, Limb, Tip };
struct Cluster {
    Vec center{},low{},high{};
    unsigned count{};
    void add(Vec p){
        if(!count)low=high=p;
        low={std::min(low.x,p.x),std::min(low.y,p.y),std::min(low.z,p.z)};
        high={std::max(high.x,p.x),std::max(high.y,p.y),std::max(high.z,p.z)};
        center=center+p;
        ++count;
    }
    unsigned sides{};
    // Оси Studio в позе привязки. Лицо смотрит вдоль -Y, макушка вдоль Z.
    float earSupport(Vec p) const {
        const Vec extent=high-low;
        const Vec delta=p-(low+high)*.5f;
        const float side=std::abs(delta.x)/extent.x;
        const float depth=(delta.y/extent.y-.125f)/.19f;
        const float level=(delta.z/extent.z+.105f)/.245f;
        const float disk=std::max(0.f,1.f-depth*depth-level*level);
        return disk*std::clamp((side-.31f)*11.f,0.f,1.f);
    }
    Region role(const Profile& profile) const {
        if(count<12 || profile.height<1.e-5f)return Region::Protected;
        const Vec size=(high-low)*(1.f/profile.height);
        const float span=std::max({size.x,size.y,size.z});
        const float z=(center.z/float(count)-profile.bottom)/profile.height;
        if(span<.025f || std::min({size.x,size.y,size.z})<span*.1f)return Region::Protected;
        if(profile.kind==Kind::Human && z>.86f && span>.083f && span<.24f && count>=60)return Region::Head;
        if(z<.14f || span<.082f)return Region::Tip;
        if(span>1.55f*std::min({size.x,size.y,size.z}))return Region::Limb;
        return Region::Core;
    }
};
}

void adjustRegions(Surface& bind,const Profile& profile){
    if(profile.kind!=Kind::Human && profile.kind!=Kind::Animal)return;
    std::map<uint64_t,Cluster> clusters;
    const auto source=bind.points;
    std::vector<std::set<unsigned>> neighbors(source.size());
    std::vector<bool> locked(source.size());
    std::map<Edge,unsigned> incidence;
    for(size_t i=0;i<source.size();++i)clusters[bind.weights.at(i)].add(source[i]);
    for(auto f:bind.faces){
        for(unsigned j=0;j<3;++j){
            unsigned a=f[j],b=f[(j+1)%3];
            ++incidence[std::minmax(a,b)];
            neighbors[a].insert(b);
            neighbors[b].insert(a);
            if(bind.weights[a]!=bind.weights[b])locked[a]=locked[b]=true;
        }
    }
    for(auto [edge,count]:incidence)if(count!=2)locked[edge.first]=locked[edge.second]=true;
    // Для парного рельефа нужна опора с обеих сторон. Исключаем высокие шлемы.
    for(size_t i=0;i<source.size();++i){
        auto& cluster=clusters.at(bind.weights[i]);
        const Vec size=cluster.high-cluster.low;
        if(locked[i] || cluster.role(profile)!=Region::Head ||
           size.z>profile.height*.136f || size.x>size.z*1.08f ||
           size.y<size.x || cluster.earSupport(source[i])<.25f)continue;
        cluster.sides|=source[i].x>(cluster.high.x+cluster.low.x)*.5f?1u:2u;
    }
    const auto normals=angleNormals(bind);
    for(size_t i=0;i<source.size();++i){
        if(locked[i] || neighbors[i].size()<3)continue;
        const auto& cluster=clusters.at(bind.weights[i]);
        const auto role=cluster.role(profile);
        if(role==Region::Protected || role==Region::Tip)continue;
        const Vec p=source[i],normal=normals[i];
        const Vec center=cluster.center*(1.f/float(cluster.count));
        const Vec size=cluster.high-cluster.low;
        const Vec radius=size*.5f;
        float shortest=std::numeric_limits<float>::max();
        float curvature=0;
        for(auto j:neighbors[i]){
            shortest=std::min(shortest,length(p-source[j]));
            curvature+=1.f-std::clamp(dot(normal,normals[j]),-1.f,1.f);
        }
        if(shortest<1.e-5f)continue;
        curvature=std::clamp(curvature/float(neighbors[i].size()),0.f,1.f);
        // Сдвиг вдоль нормали сохраняет продольное положение. У конечностей
        // исключаем торцы, чтобы не удлинять цепь костей.
        Vec radial=p-center;
        float correction=0;
        if(role==Region::Head){
            // Только верх черепа. Нижняя часть лица сохраняет мимику.
            float crown=std::clamp((p.z-center.z)/radius.z*1.8f,0.f,1.f);
            Vec q=p-(cluster.high+cluster.low)*.5f;
            Vec u{q.x/radius.x,q.y/radius.y,q.z/radius.z};
            const float distance=length(u);
            if(distance<.65f)continue;
            correction=dot(q,normal)*(1.05f/distance-1.f)*.65f*crown;
        }else{
            if(role==Region::Limb){
                float longest=std::max({size.x,size.y,size.z});
                if(size.x==longest)radial.x=0;
                else if(size.y==longest)radial.y=0;
                else radial.z=0;
            }
            const float strength=role==Region::Limb?.075f:.045f;
            correction=dot(radial,normal)*strength*std::clamp(curvature*5.f,0.f,1.f);
        }
        const float limit=shortest*.22f;
        bind.points[i]=p+normal*std::clamp(correction,-limit,limit);
        if(role==Region::Head && cluster.sides==3u){
            const float offset=std::min(size.x*.09f*cluster.earSupport(p),shortest*.70f);
            bind.points[i].x+=std::copysign(offset,p.x-(cluster.high.x+cluster.low.x)*.5f);
        }
    }
}
}
