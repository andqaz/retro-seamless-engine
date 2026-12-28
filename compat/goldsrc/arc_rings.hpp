/**
 * Поиск пар поперечных колец на деталях Studio. Замкнутый контур и связи
 * между уровнями отличают цилиндр от одиночной плоской панели.
 */
#pragma once
#include "arc_surface.hpp"
#include <map>

namespace rse::arc {
using EdgeMap=std::unordered_map<unsigned,Edge>;
struct Ring {
    std::vector<short> ids;
    bspPoint center{};
    float radius{};
};
/// Проверяет последовательность рёбер по окружности в локальной системе кости.
inline bool fitRing(Ring& ring,const std::vector<bspPoint>& pos,const EdgeMap& edges,bspPoint axis){
    auto& ids=ring.ids;
    if(ids.size()<5 || ids.size()>33)return false;
    for(auto i:ids)ring.center=ring.center+pos[i];
    ring.center=ring.center*(1.f/float(ids.size()));
    auto radial=[&](short i){return pos[i]-ring.center;};
    for(auto i:ids)ring.radius=std::max(ring.radius,std::sqrt(dot(radial(i),radial(i))));
    if(!(ring.radius>.08f && ring.radius<256))return false;
    ids.erase(std::remove_if(ids.begin(),ids.end(),[&](short i){
        return dot(radial(i),radial(i))<.01f*ring.radius*ring.radius;
    }),ids.end());
    if(ids.size()<5)return false;
    auto x=unitVector(radial(ids.front())),y=cross(axis,x);
    auto angle=[&](short i){return std::atan2(dot(y,radial(i)),dot(x,radial(i)));};
    std::sort(ids.begin(),ids.end(),[&](short i,short j){return angle(i)<angle(j);});
    float step=6.2831853f/float(ids.size());
    for(size_t k=0;k<ids.size();k++){
        auto a=ids[k],b=ids[(k+1)%ids.size()];
        float gap=angle(b)-angle(a)+(k+1==ids.size()?6.2831853f:0.f);
        if(std::abs(gap-step)>.14f*step || dot(radial(a),radial(a))<.84f*ring.radius*ring.radius ||
           !edges.count(key(a,b)))return false;
    }
    return true;
}
/// Назначает прогиб ободам и диагоналям одной боковой панели без смещения оси.
inline void roundRings(const std::vector<bspPoint>& pos,const std::vector<unsigned char>& bones,EdgeMap& edges){
    for(auto axis:{bspPoint{1,0,0},bspPoint{0,1,0},bspPoint{0,0,1}}){
        std::map<std::pair<int,int>,Ring> layers;
        for(short i=0;i<int(pos.size());++i){
            float z=dot(pos[i],axis);
            if(!(std::abs(z)<65536))return;
            layers[{bones[i],int(std::round(z*16))}].ids.push_back(i);
        }
        Ring* prev=nullptr;
        for(auto& item:layers){
            auto& r=item.second;
            if(!fitRing(r,pos,edges,axis))continue;
            auto p=prev;
            prev=&r;
            if(!p || p->ids.size()!=r.ids.size() || bones[p->ids[0]]!=bones[r.ids[0]])continue;
            auto offset=cross(axis,p->center-r.center);
            float radius=std::min(p->radius,r.radius);
            if(dot(offset,offset)>.01f*radius*radius)continue;
            size_t links=0;
            for(auto a:p->ids)for(auto b:r.ids)if(edges.count(key(a,b)))++links;
            if(links<r.ids.size())continue;
            auto curve=[&](short a,short b,bspPoint ca,bspPoint cb){
                auto it=edges.find(key(a,b));
                if(it==edges.end() || it->second.uses!=2)return;
                auto u=pos[a]-ca,v=pos[b]-cb;
                float cosine=dot(unitVector(u),unitVector(v));
                if(cosine<.20f || cosine>.996f)return;
                float factor=1.f/std::sqrt(.5f+.5f*cosine)-1.f;
                it->second.bulge=(u+v)*(.5f*factor);
            };
            for(auto ring:{p,&r})for(size_t i=0;i<ring->ids.size();i++)
                curve(ring->ids[i],ring->ids[(i+1)%ring->ids.size()],ring->center,ring->center);
            for(auto a:p->ids)for(auto b:r.ids)curve(a,b,p->center,r.center);
        }
    }
}
}
