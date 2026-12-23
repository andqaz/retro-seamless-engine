/**
 * Чтение узлов видимости и светящихся поверхностей из локального BSP30.
 * Не загружает внешние WAD и не использует имена уровней.
 */
#pragma once
#include "room_field.hpp"
#include <cstring>
#ifndef RSE_CLASSIC_LIGHT
#include "emission.hpp"
#include "surface_response.hpp"
#endif
#include <cctype>
#include <string>
namespace rse::studio {
namespace bsp {
using Bytes=std::vector<unsigned char>;


template<class T> T read(const Bytes& bytes,size_t offset){
    if(offset>bytes.size() || bytes.size()-offset<sizeof(T))throw std::invalid_argument("BSP range");
    T value{};
    std::memcpy(&value,bytes.data()+offset,sizeof(T));
    return value;
}
inline Bytes section(const Bytes& data,size_t id){
    auto base=read<unsigned>(data,4+id*8),size=read<unsigned>(data,8+id*8);
    if(base>data.size() || size>data.size()-base)throw std::invalid_argument("BSP section");
    return {data.data()+base,data.data()+base+size};
}
/// Нормаль задаёт полусферу излучения. Цвет оценивается по ярким пикселям палитры.
inline void emitter(RoomField& room,const Bytes& tex,const Bytes& info,const Bytes& planes,
                    const Bytes& faces,size_t face,const std::vector<Point>& vertices){
    if(vertices.size()<3 || room.lights.size()>=1024 || tex.size()<4)return;
    size_t material=read<unsigned short>(faces,face+10);
    auto id=read<unsigned>(info,material*40+32);
    if(id>=read<unsigned>(tex,0) || id>=(tex.size()-4)/4)return;
    size_t offset=read<unsigned>(tex,4+4*id);
    if(offset>tex.size() || tex.size()-offset<40)return;
    auto name=reinterpret_cast<const char*>(tex.data()+offset);
    std::string label(name,strnlen(name,16));
    for(auto& ch:label)ch=char(std::tolower(static_cast<unsigned char>(ch)));
#ifdef RSE_CLASSIC_LIGHT
    if(label.find('~')==label.npos)return;
    bool screen=label.find("crt")!=label.npos || label.find("screen")!=label.npos;
    if(!screen && label.find("light")==label.npos && label.find("lgt")==label.npos &&
       label.find("lght")==label.npos && label.find("spot")==label.npos && label.find("lamp")==label.npos)return;
#else
    bool marked=label.find('~')!=label.npos;
    bool screen=label.find("crt")!=label.npos || label.find("screen")!=label.npos ||
                label.find("_cmp")!=label.npos || label.find("_comp")!=label.npos;
    bool unknown=!screen && label.find("light")==label.npos && label.find("lgt")==label.npos &&
       label.find("lght")==label.npos && label.find("spot")==label.npos && label.find("lamp")==label.npos;
#endif
    auto normal=read<Point>(planes,20u*size_t(read<unsigned short>(faces,face)));
    if(read<unsigned short>(faces,face+2))normal=normal*(-1);
    if(!(dot(normal,normal)>.95f && dot(normal,normal)<1.05f))return;
    Point center{};
    float area=0;
    for(size_t i=0;i<vertices.size();++i){
        center=center+vertices[i];
        area+=dot(normal,cross(vertices[i],vertices[(i+1)%vertices.size()]))*.5f;
    }
    area=std::abs(area);
#ifdef RSE_CLASSIC_LIGHT
    if(area<32)return;
    center=center*(1.f/float(vertices.size()))+normal*3.f;
    Point tint=screen?Point{.37f,.58f,1}:Point{.94f,.97f,1};
    size_t w=read<unsigned>(tex,offset+16),h=read<unsigned>(tex,offset+20);
    size_t pixels=read<unsigned>(tex,offset+24),last=read<unsigned>(tex,offset+36);
    if(w && h && w<=2048 && h<=2048 && pixels && last && pixels<=tex.size()-offset &&
       last<=tex.size()-offset && w*h<=tex.size()-offset-pixels && w*h/64+770<=tex.size()-offset-last){
        auto palette=offset+last+w*h/64+2;
        Point total{};
        for(size_t j=0;j<w*h;j+=std::max(size_t(1),w*h/1024)){
            auto idx=palette+3*tex[offset+pixels+j];
            Point c{float(tex[idx]),float(tex[idx+1]),float(tex[idx+2])};
            total=total+c*dot(c,c);
        }
        float peak=std::max({total.x,total.y,total.z});
        if(peak>0)tint=total*(1.f/peak);
    }
    float power=std::clamp(32.f+std::sqrt(area)*2.1f,48.f,172.f);
#else
    if(area<32 || (!marked && (area<512 || label=="sky" || (!label.empty() && label.front()=='!'))))return;
    center=center*(1.f/float(vertices.size()))+normal*3.f;
    Point tint=screen?Point{.37f,.58f,1}:Point{.94f,.97f,1};
    size_t w=read<unsigned>(tex,offset+16),h=read<unsigned>(tex,offset+20);
    size_t pixels=read<unsigned>(tex,offset+24),last=read<unsigned>(tex,offset+36);
    float confidence=0;
    if(w && h && w<=2048 && h<=2048 && pixels && last && pixels<=tex.size()-offset &&
       last<=tex.size()-offset && w*h<=tex.size()-offset-pixels && w*h/64+770<=tex.size()-offset-last){
        auto palette=offset+last+w*h/64+2;
        if(!marked){
            Point mean{};
            int count=0;float second=0;
            for(size_t j=0;j<w*h;j+=std::max(size_t(1),w*h/64)){
                auto idx=palette+3*tex[offset+pixels+j];
                Point pixel{float(tex[idx]),float(tex[idx+1]),float(tex[idx+2])};
                mean=mean+pixel;
                float y=dot(pixel,{.21f,.72f,.07f})/255.f;
                second+=y*y;
                ++count;
            }
            if(area>=512 && room.surfaces.size()<8192){
                Point lo=vertices[0],hi=lo;
                for(auto v:vertices){
                    lo={std::min(lo.x,v.x),std::min(lo.y,v.y),std::min(lo.z,v.z)};
                    hi={std::max(hi.x,v.x),std::max(hi.y,v.y),std::max(hi.z,v.z)};
                }
                Point color=mean*(1.f/(255.f*count));
                float y=dot(color,{.21f,.72f,.07f});
                auto response=surfaceResponse(label,color,std::sqrt(std::max(0.f,second/count-y*y)));
                Point albedo=response.albedo;
                if(std::abs(normal.z)<.25f)room.walls.push_back({lo,hi,albedo});
                // Крупная грань получает несколько точек выборки, чтобы один
                // светлый участок не окрашивал всю длину коридора.
                auto middle=center-normal*3.f;
                if(area>11000 && vertices.size()==4 && room.surfaces.size()<8189){
                    for(auto corner:vertices)
                        room.surfaces.push_back({(middle+corner)*.5f,normal,albedo,area*.25f,response.gloss});
                }else room.surfaces.push_back({middle,normal,albedo,area,response.gloss});
            }
            return;
        }
        EmissionFeatures features;
        Point total{};float intensity=0;
        for(size_t j=0;j<w*h;j+=std::max(size_t(1),w*h/1024)){
            auto idx=palette+3*tex[offset+pixels+j];
            Point c{float(tex[idx]),float(tex[idx+1]),float(tex[idx+2])};
            // Яркие цветные элементы люминофора важнее нейтральной рамки.
            float hi=std::max({c.x,c.y,c.z}),lo=std::min({c.x,c.y,c.z});
            size_t u=j%w,v=j/w;
            features.add(c.x,c.y,c.z,u>=w/4 && u<3*w/4 && v>=h/4 && v<3*h/4);
            float weight=dot(c,c)*(1.f+(hi-lo)*.018f);
            total=total+c*weight;
            intensity+=weight;
        }
        confidence=features.score();
        float peak=std::max({total.x,total.y,total.z});
        if(peak>0){
            if(screen && peak<70.f*intensity)return;
            tint=total*(1.f/peak);
            // Приближение линейной энергии по компонентам палитры.
            tint={tint.x*tint.x,tint.y*tint.y,tint.z*tint.z};
            if(screen){
                // Подавляем серую составляющую корпуса при наличии ярких цветных пикселей.
                float contrast=1.f-std::min({tint.x,tint.y,tint.z});
                Point squared{tint.x*tint.x,tint.y*tint.y,tint.z*tint.z};
                tint=tint*(1.f-contrast)+squared*contrast;
            }
        }
    }
    if(!marked || (unknown && (confidence<.85f || label.find("sw")!=label.npos)))return;
    float power=std::clamp(32.f+std::sqrt(area)*2.1f,48.f,172.f)*(unknown?.38f:(screen?.93f+.48f*confidence:.96f+.12f*confidence));
    // Площадь определяет мощность, дальность зависит от её квадратного корня.
    float radius=std::sqrt(power)*(screen?21.f:37.f);
#endif
    // Панель над переключаемым светильником принадлежит той же группе.
    // Не оставляем её в запечённом слое при выключении лампы.
    if(!screen){
        for(auto& light:room.lights){
            if(!light.style || dot(light.p-center,light.p-center)>18.f*18.f)continue;
            if(dot(light.color,tint)<.75f)continue;
            light.axis=normal;
#ifdef RSE_CLASSIC_LIGHT
            light.radius=std::max(light.radius,420.f);
            return;
        }
    }
    room.lights.push_back({center,screen?power*.46f:power,tint,normal,screen?160.f:444.f});
#else
            light.radius=std::max(light.radius,radius);
            return;
        }
    }
    room.lights.push_back({center,screen?power*.60f:power,tint,normal,radius});
#endif
}
/// Преобразует разделяющие плоскости и индексы дочерних узлов в дерево лучей.
inline void visibility(RoomField& field,const Bytes& nodes,const Bytes& planes){
    if(nodes.size()/24>65536)return;
    for(size_t i=0;i+24<=nodes.size();i+=24){
        auto plane=read<unsigned>(nodes,i);
        if(plane>=planes.size()/20)throw std::invalid_argument("BSP plane");
        field.nodes.push_back({read<Point>(planes,plane*20),read<float>(planes,plane*20+12),
            read<short>(nodes,i+4),read<short>(nodes,i+6)});
    }
}
}}
