/**
 * Сопоставляет атласы скелетных моделей Studio v10 с текстурами OpenGL.
 * Использует опубликованную Studio таблицу уже загруженной модели.
 * Не зависит от имён файлов, персонажей или уровней.
 */
#pragma once
#include "../enhance/material_gl.hpp"
#include <cstdint>
#include <cstring>

namespace rse::studio {
/// Регистрирует подготовленные RGB-карты. Для обычной многокостной
/// модели остаётся очередь непрозрачных текстур.
/// Заголовок принадлежит движку и не сохраняется после вызова.
inline void registerMaterials(const unsigned char* header){
    if(!header)return;
    auto read=[&](size_t offset){
        uint32_t value{};
        std::memcpy(&value,header+offset,sizeof(value));
        return value;
    };
    if(read(0)!=0x54534449 || read(4)!=10)return;
    const auto length=read(72);
    if(length<244 || length>67108864 || read(140)>128)return;
    const auto count=read(180),start=read(184);
    if(!count || count>256 || start<244 || start>length || count>(length-start)/80)return;
    const bool actor=read(140)>=8;
#ifdef RSE_ATLAS_RGB
    constexpr uint32_t rgbMarker=0x32435352; // RSC2 в хвосте имени текстуры.
    const auto table=read(188);
#else
    if(!actor)return;
#endif
    for(unsigned i=0;i<count;++i){
        const size_t at=start+i*80;
        if(read(at+64)!=0)continue;
#ifdef RSE_ATLAS_RGB
        const auto marker=read(at+56);
        unsigned scale=1;
#ifdef RSE_FORM
        // RSC4 хранит два RGB-текселя на каждую ось исходной карты.
        // UV нормализует сам Studio, палитра и заголовок размеров сохраняются.
        if(marker==0x34435352)scale=2;
#endif
        if((marker==rgbMarker || scale==2) && std::memchr(header+at,0,56) && table<=length){
            const auto offset=read(at+60),w=read(at+68),h=read(at+72);
            if(offset>=start+80*count && offset<table && w<=512/scale && h<=512/scale && 3*w*h*scale*scale<=table-offset &&
               material::registerRGB(read(at+76),w*scale,h*scale,header+offset))continue;
        }
#endif
        if(actor)material::registerCharacter(read(at+76),read(at+68),read(at+72));
    }
}
}
