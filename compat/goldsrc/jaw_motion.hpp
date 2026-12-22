/**
 * Плавная анимация лицевой сетки в тестовом клиенте GoldSrc.
 * Читает вторую привязку JAW1, смешивает направления и позиции в позе
 * скелета и возвращает результат в локальные оси основной кости Studio.
 */
#pragma once
#include "actor_shadow.hpp"

namespace rse::studio {
/// Обрабатывает только подготовленные карты лица. Неизвестный формат пропускается,
/// повреждённый диапазон отменяет использование временной копии модели.
template<class Write>
inline bool flexJaw(const unsigned char* src,const BoneMatrix* bones,unsigned count,
                    unsigned table,Write& touch,std::vector<unsigned char>& copy){
    if(table<252 || std::memcmp(src+table-8,"JAW1",4))return true;
    auto read=[src](unsigned at){
        unsigned value{};
        std::memcpy(&value,src+at,4);
        return value;
    };
    auto vectorAt=[src](unsigned at){
        Point value{};
        std::memcpy(&value,src+at,12);
        return value;
    };
    const auto end=table-8, length=read(table-4);
    if(!length || length>end-244)return false;
    unsigned cursor=end-length;
    constexpr unsigned record=40;
    while(cursor<end){
        if(end-cursor<8)return false;
        auto part=read(cursor),n=read(cursor+4);
        cursor+=8;
        if(!n || n>2048 || n>(end-cursor)/record || part<244 || part>end-112)return false;
        auto nv=read(part+80),vb=read(part+84),vp=read(part+88);
        auto nn=read(part+92),nb=read(part+96),np=read(part+100);
        if(nv>2048 || nn>2048 || nv>end/12 || nn>end/12 ||
           vp<244 || vp>end-12*nv || vb<244 || vb>end-nv ||
           np<244 || np>end-12*nn || nb<244 || nb>end-nn)return false;
        touch(vp,nv*12);
        touch(np,nn*12);
        for(unsigned k=0;k<n;++k,cursor+=record){
            const auto v=read(cursor),normal=read(cursor+4),alt=read(cursor+8);
            if(v>=nv || normal>=nn || alt>=count)return false;
            const unsigned bone=src[vb+v];
            if(bone>=count || src[nb+normal]!=bone || bone==alt)return false;
            float w{};
            std::memcpy(&w,src+cursor+12,4);
            if(!(w>0 && w<=.501f))return false;
            const auto& a=bones[bone];
            const auto& b=bones[alt];
            auto inverse=[&](Point d){
                auto component=[&](unsigned j){
                    return a.row[0][j]*d.x+a.row[1][j]*d.y+a.row[2][j]*d.z;
                };
                return Point{component(0),component(1),component(2)};
            };
            const auto at=vp+12*v,nt=np+12*normal;
            auto p=vectorAt(at)*(1-w)+inverse(b.map(vectorAt(cursor+16))-a.position())*w;
            auto dir=vectorAt(nt)*(1-w)+inverse(b.map(vectorAt(cursor+28))-b.position())*w;
            const auto norm=dot(dir,dir);
            if(!(norm>.00001f && norm<4.f && dot(p,p)<1.e10f))return false;
            dir=dir*(1.f/std::sqrt(norm));
            std::memcpy(copy.data()+at,&p,12);
            std::memcpy(copy.data()+nt,&dir,12);
        }
    }
    return cursor==end;
}
}

