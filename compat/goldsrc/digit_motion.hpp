/**
 * Контакт пальцев со скелетной сеткой в клиенте GoldSrc.
 * Читает необязательную секцию DIG1 упаковщика, вычисляет общий коэффициент
 * для пяти пальцев и сжимает только их временные позиции при контакте.
 */
#pragma once
#include "actor_shadow.hpp"
#include "finger_pose.hpp"

namespace rse::studio {
/// Возвращает false при нарушении формата. Исходную модель никогда не изменяет.
template<class Write>
inline bool flexDigits(const unsigned char* src,const BoneMatrix* bones,unsigned cursor,
        unsigned table,unsigned count,float height,
        std::vector<unsigned char>& copy,Write& touch) {
    if(cursor>table || table-cursor<12 || std::memcmp(src+cursor,"DIG1",4))return true;
    auto read=[src](unsigned at) {
        unsigned v{};
        std::memcpy(&v,src+at,4);
        return v;
    };
    auto point=[src](unsigned at) {
        Point p;
        std::memcpy(&p,src+at,sizeof(p));
        return p;
    };
    const unsigned samples=read(cursor+4), hands=read(cursor+8);
    cursor+=12;
    if(samples>4096 || hands>12 || samples>(table-cursor)/16)return false;
    const unsigned start=cursor;
    cursor+=samples*16;
    if(hands>(table-cursor)/28)return false;
    const unsigned extra=cursor+hands*28;
    const bool articulated=table-extra>=4 && !std::memcmp(src+extra,"JNT2",4);
    if(articulated && hands>(table-extra-4)/fingers::jointRecord)return false;
    constexpr unsigned fingerVertices=30, fingers=5, ringSize=7;
    constexpr unsigned total=fingers*fingerVertices;
    for(unsigned hand=0;hand<hands;++hand,cursor+=28){
        const unsigned part=read(cursor),at=read(cursor+4),bone=read(cursor+8);
        if(read(cursor+12)!=total || bone>=count || part<244 || part>table-112 ||
           at<244 || at>table || total>(table-at)/12)return false;
        const unsigned base=read(part+88),vertices=read(part+80);
        if(at<base || (at-base)%12 || vertices>2048 || (at-base)/12+total>vertices)return false;
        if(articulated){
            if(!fingers::pose(src,bones,start,samples,cursor,extra+4+hand*fingers::jointRecord,count,table,height,touch,copy))
                return false;
            continue;
        }
        const Point palm=point(cursor+16), origin=bones[bone].map(palm);
        Point probes[fingers*3]{};
        unsigned index=0;
        for(unsigned digit=0;digit<fingers;++digit){
            const unsigned offset=at+12*fingerVertices*digit;
            for(unsigned ring=1;ring<4;++ring){
                Point sum{};
                for(unsigned i=0;i<ringSize;++i)sum=sum+point(offset+12*(ring*ringSize+i));
                probes[index++]=bones[bone].map(sum*(1.f/ringSize));
            }
        }
        float closest=height*height;
        for(unsigned j=0;j<samples;++j){
            const unsigned pos=start+16*j, other=read(pos);
            if(other>=count)return false;
            if(other==bone)continue;
            const Point q=bones[other].map(point(pos+4));
            const Point delta=q-origin;
            if(dot(delta,delta)>.0144f*height*height)continue;
            for(Point finger:probes){
                const Point d=q-finger;
                closest=std::min(closest,dot(d,d));
            }
        }
        // Общее плавное движение удерживает расстояния между фалангами.
        const float t=std::clamp((.031f-std::sqrt(closest)/height)/.016f,0.f,1.f);
        if(t<=0)continue;
        touch(at,12*total);
        const float scale=1.f-.997f*t*t*(3.f-2.f*t);
        for(unsigned v=0;v<total;++v){
            const unsigned offset=at+12*v;
            const Point newPoint=palm+(point(offset)-palm)*scale;
            std::memcpy(copy.data()+offset,&newPoint,sizeof(newPoint));
        }
    }
    return true;
}
}

