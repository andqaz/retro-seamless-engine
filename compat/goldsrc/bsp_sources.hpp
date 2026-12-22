/**
 * Чтение узлов видимости и светящихся поверхностей из локального BSP30.
 * Не загружает внешние WAD и не использует имена уровней.
 */
#pragma once
#include "room_field.hpp"
#include <cstring>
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
    if(label.find('~')==label.npos)return;
    bool screen=label.find("crt")!=label.npos || label.find("screen")!=label.npos;
    if(!screen && label.find("light")==label.npos && label.find("lgt")==label.npos &&
       label.find("lght")==label.npos && label.find("spot")==label.npos && label.find("lamp")==label.npos)return;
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
    // Панель над переключаемым светильником принадлежит той же группе.
    // Не оставляем её в запечённом слое при выключении лампы.
    if(!screen){
        for(auto& light:room.lights){
            if(!light.style || dot(light.p-center,light.p-center)>18.f*18.f)continue;
            if(dot(light.color,tint)<.75f)continue;
            light.axis=normal;
            light.radius=std::max(light.radius,420.f);
            return;
        }
    }
    room.lights.push_back({center,screen?power*.46f:power,tint,normal,screen?160.f:444.f});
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
