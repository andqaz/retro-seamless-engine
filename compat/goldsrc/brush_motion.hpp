/**
 * Позиционирует дополнительные грани кистевых моделей по событиям HUD_AddEntity.
 * Читает интерполированную позу ABI GoldSrc v7 только во время вызова клиента.
 */
#pragma once
#include "brush_curves.hpp"
#include <cstring>
namespace rse::studio::bsp {
struct BrushMotion {
    unsigned id;
    Point origin,angles;
    /// Применяет тот же порядок поворотов, что и при выводе BSP-модели.
    void append(const std::vector<ArcPatch>& local,std::vector<ArcPatch>& world)const{
        constexpr float rad=.01745329252f;
        auto r=angles*rad;
        float c=std::cos(r.y),s=std::sin(r.y),p=std::cos(r.x),q=std::sin(r.x);
        float u=std::cos(r.z),v=std::sin(r.z);
        auto rotate=[&](Point a){
            float y=u*a.y-v*a.z,z=v*a.y+u*a.z,x=p*a.x+q*z;
            return Point{c*x-s*y,s*x+c*y,p*z-q*a.x};
        };
        for(auto f:local){
            f.a=rotate(f.a)+origin;
            f.b=rotate(f.b)+origin;
            f.span=rotate(f.span);
            f.normal=rotate(f.normal);
            f.taper=rotate(f.taper);
            world.push_back(f);
        }
    }
};
using MovingParts=std::unordered_map<unsigned,std::vector<ArcPatch>>;
class MotionFrame {
    std::array<BrushMotion,512> poses{};
    size_t count{};
public:
    std::vector<ArcPatch> visible;
    /// Принимает только непрозрачные модели *N с подтверждённым номером в precache.
    void record(const void* entity,const char* name){
        if(!entity || !name || *name!='*' || count>=poses.size())return;
        unsigned id=0;
        for(auto p=name+1;*p;++p){
            if(*p<'0' || *p>'9' || id>51)return;
            id=10*id+unsigned(*p-'0');
        }
        if(!id || id>=512)return;
        constexpr size_t stateSize=340,current=8+2*stateSize;
        constexpr size_t renderOrigin=8+3*stateSize+4+64*28+8+52+4;
        auto bytes=static_cast<const unsigned char*>(entity);
        int mode{},index{};
        std::memcpy(&mode,bytes+current+72,4);
        std::memcpy(&index,bytes+current+40,4);
        if(mode || index!=int(id+1))return;
        BrushMotion m{id,{},{}};
        std::memcpy(&m.origin,bytes+renderOrigin,sizeof(Point));
        std::memcpy(&m.angles,bytes+renderOrigin+sizeof(Point),sizeof(Point));
        if(dot(m.origin,m.origin)<1.e10f && dot(m.angles,m.angles)<1.e12f)poses[count++]=m;
    }
    /// Сбрасывает позы, если проход отключён или мир ещё не загружен.
    void clear(){visible.clear();count=0;}
    /// Готовит грани видимых объектов, не перенося позы на следующий кадр.
    void resolve(const MovingParts& parts){
        visible.clear();
        for(size_t i=0;i<count;i++){
            auto it=parts.find(poses[i].id);
            if(it!=parts.end() && visible.size()+it->second.size()<=8192)
                poses[i].append(it->second,visible);
        }
        count=0;
    }
};
inline thread_local MotionFrame motion;
}
