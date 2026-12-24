/**
 * Карты поверхности для статических текстур OpenGL и Direct3D.
 * Оценивает нормаль в координатах UV и параметры ORM по цвету и рельефу.
 * Для фиксированного конвейера запекает отклик в копию исходного уровня.
 */
#pragma once
#include "settings.hpp"
#include "scene_light.hpp"
#include <algorithm>
#include <cmath>
#include <vector>
#include <cstring>
namespace rse::maps {
/// Нормаль в пространстве текстуры и каналы окклюзии, шероховатости, металличности.
struct Sample { float nx,ny,nz,ao,roughness,metal; };
using Image=std::vector<unsigned>;

/// Возвращает карту в исходном размере. Пустой результат означает неверный размер.
inline std::vector<Sample> derive(const Image& pixels,unsigned w,unsigned h){
    if(w<8 || h<8 || w>1024 || h>1024 || pixels.size()!=w*h)return {};
    std::vector<float> heights(w*h);
    std::vector<Sample> map(w*h);
    for(unsigned i=0;i<w*h;++i){
        unsigned c=pixels[i];
        heights[i]=(float(c&255)+2.f*((c>>8)&255)+float((c>>16)&255))/1020.f;
    }
    for(unsigned j=0;j<h;++j)for(unsigned i=0;i<w;++i){
        unsigned index=j*w+i,c=pixels[index];
        auto& m=map[index];
        m={0,0,1,1,1,0};
        if((c>>24)!=255 || i<2 || j<2 || i+2>=w || j+2>=h)continue;
        float y=heights[index];
        auto read=[&](unsigned k){return (pixels[k]>>24)==255?heights[k]:y;};
        float l=read(index-1),r=read(index+1),u=read(index-w),d=read(index+w);
        float dx=l-r,dy=u-d;
        float x2=read(index-2)-read(index+2),y2=read(index-2*w)-read(index+2*w);
        float curve=y-.25f*(l+r+u+d);
        // Изолированное зерно и границы надписей не образуют склон.
        float trust=std::clamp(1.f-5.f*std::abs(curve)-1.4f*(std::abs(dx)+std::abs(dy)),0.f,1.f);
        float slope=trust*std::clamp((std::abs(dx)+std::abs(dy)-.009f)*40.f,0.f,1.f)*(1.6f+std::clamp(26.f*(dx*x2+dy*y2),0.f,1.f));
        dx=(dx+.36f*x2)*slope;
        dy=(dy+.36f*y2)*slope;
        float inv=1.f/std::sqrt(1.f+dx*dx+dy*dy);
        int a=c&255,b=(c>>8)&255,e=(c>>16)&255;
        float chroma=float((std::max)({a,b,e})-(std::min)({a,b,e}))/255.f;
        float neutral=std::clamp(1.f-5.f*chroma,0.f,1.f);
        float metal=neutral*std::clamp((y-.23f)*2.f,0.f,.72f)*trust;
        float rough=std::clamp(.78f+2.f*std::abs(curve)-.55f*metal,.26f,1.f);
        m={dx*inv,dy*inv,inv,1.f+std::clamp(curve*trust*1.5f,-.13f,0.f),rough,metal};
    }
    return map;
}

/// Запекает только согласованные склоны до апскейла на рабочем потоке.
/// Альфа-атласы пропускаются целиком, ровные участки и кромки сохраняют цвет.
inline void terrain(Image& pixels,unsigned w,unsigned h){
    if(scene::relief<=0 || w<32 || h<32 ||
       std::any_of(pixels.begin(),pixels.end(),[](unsigned c){return (c>>24)!=255;}))return;
    const auto map=derive(pixels,w,h);
    if(map.empty())return;
    for(unsigned y=2;y+2<h;++y)for(unsigned x=2;x+2<w;++x){
        const unsigned i=y*w+x;
        const auto& m=map[i];
        const float dx=map[i-1].nx+map[i+1].nx+map[i-w].nx+map[i+w].nx;
        const float dy=map[i-1].ny+map[i+1].ny+map[i-w].ny+map[i+w].ny;
        if(dx*m.nx+dy*m.ny<=0)continue;
        // Сохраняем матовые грунты. Узкая полоса отражения следует наклону металла.
        if(m.metal<.18f || m.roughness>.69f)continue;
        const float slope=std::clamp(1.f-2.4f*std::abs(.24f*dy+.08f*dx+.16f),0.f,1.f);
        const float shine=m.metal*(1.f-m.roughness);
        const float gain=1.f+scene::relief*slope*slope*shine*.55f;
        const unsigned c=pixels[i];
        unsigned result=0xff000000;
        for(int s:{0,8,16})result|=unsigned((std::min)(255.f,((c>>s)&255)*gain+.5f))<<s;
        pixels[i]=result;
    }
}

/// Переносит мягкий направленный отклик в RGB. Альфа остаётся неизменной.
inline void bake(Image& pixels,unsigned w,unsigned h){
    if(enhance::texturesOnly)return;
    auto map=derive(pixels,w,h);
    for(size_t i=0;i<map.size();++i){
        auto m=map[i];
        float incline=-.52f*m.nx-.76f*m.ny;
        float gloss=(1.f-m.roughness)*(.3f+m.metal);
        float gain=m.ao*(1.f+std::clamp(incline*(.65f+gloss)+.24f*(m.nz-1.f),-.21f,.23f));
        unsigned c=pixels[i],out=c&0xff000000;
        for(int s:{0,8,16})out|=unsigned((std::min)(255.f,((c>>s)&255)*gain+.5f))<<s;
        pixels[i]=out;
    }
}
}
