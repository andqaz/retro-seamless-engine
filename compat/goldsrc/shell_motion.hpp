/**
 * Управляет выступом дополнительных оболочек Studio по позе скелета.
 * Использует только диапазоны, описанные упаковщиком RSEF. Исходные
 * данные движка неизменны. Вдали от контакта нет копирования сетки.
 */
#pragma once
#include "actor_shadow.hpp"
#include "pose_cache.hpp"
#ifdef RSE_VISAGE
#include "jaw_motion.hpp"
#endif
#ifdef RSE_DIGITS
#include "digit_motion.hpp"
#include "palm_motion.hpp"
#endif

namespace rse::studio {
/// Возвращает временный заголовок при сближении рук и головы.
/// Копия принадлежит вызывающему коду до следующего экземпляра модели.
inline unsigned char* flexShell(const unsigned char* src,const BoneMatrix* bones,
                                std::vector<unsigned char>& copy,PoseCache* cache=nullptr){
    if(!src || !bones || std::memcmp(src+64,"RSEF",4)!=0)return nullptr;
    auto word=[src](unsigned at){
        unsigned value;
        std::memcpy(&value,src+at,4);
        return value;
    };
    const unsigned size=word(72),table=word(184),prefix=word(188),count=word(140);
    unsigned cursor=word(68);
    if(word(0)!=0x54534449 || word(4)!=10 || count>128 || !count ||
       prefix>size || prefix>16*1024*1024 || table>prefix || table<256 ||
       cursor<244 || cursor>table-12)return nullptr;
    auto point=[src](unsigned at){
        Point p;
        std::memcpy(&p,src+at,sizeof(p));
        return p;
    };
    const auto patches=word(cursor),probes=word(cursor+4);
    float height;
    std::memcpy(&height,src+cursor+8,4);
    cursor+=12;
    if(!(height>0 && height<65536) || patches>64 || probes>128 || probes>(table-cursor)/16)return nullptr;
    Point hands[128]{};
    for(unsigned i=0;i<probes;++i,cursor+=16){
        if(word(cursor)>=count)return nullptr;
        hands[i]=bones[word(cursor)].map(point(cursor+4));
    }
    bool active=false;
    auto touch=[&](unsigned offset,unsigned bytes){
        if(!active){
            if(cache)cache->begin(src,prefix,table,copy);
            else copy.assign(src,src+prefix);
            active=true;
        }
        if(cache)cache->mark(offset,bytes);
    };
    for(unsigned i=0;i<patches;++i){
        if(table-cursor<28)return nullptr;
        const unsigned part=word(cursor),at=word(cursor+4),bone=word(cursor+8),n=word(cursor+12);
        if(bone>=count || n>2048 || part>table-112 || part<244 || at<244 ||
           at>table || n>(table-at)/12 || n>(table-cursor-28)/12)return nullptr;
        const auto start=word(part+88),vertices=word(part+80);
        if(at<start || (at-start)%12 || vertices>2048 || (at-start)/12+n>vertices)return nullptr;
        Point center=bones[bone].map(point(cursor+16));
        cursor+=28;
        float distance=height;
        for(unsigned j=0;j<probes;++j){
            Point d=center-hands[j];
            distance=std::min(distance,std::sqrt(dot(d,d)));
        }
        float t=std::clamp((.088f-distance/height)/.042f,0.f,1.f);
        if(t>0){
            // При полном контакте поверхность уходит чуть ниже исходной кожи.
            touch(at,12*n);
            const float weight=t*t*(3-2*t)*1.04f;
            for(unsigned v=0;v<n;++v){
                const Point original=point(at+12*v);
                const Point p=original+(point(cursor+12*v)-original)*weight;
                std::memcpy(copy.data()+at+12*v,&p,sizeof(p));
            }
        }
        cursor+=12*n;
    }
#ifdef RSE_DIGITS
    if(!flexPalms(src,bones,cursor,table,count,height,copy,touch))return nullptr;
    if(!flexDigits(src,bones,cursor,table,count,height,copy,touch))return nullptr;
#endif
#ifdef RSE_VISAGE
    if(!flexJaw(src,bones,count,table,touch,copy))return nullptr;
#endif
    return active?copy.data():nullptr;
}
}
