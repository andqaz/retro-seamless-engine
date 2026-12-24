/**
 * Конвертер освещения. У Quake I формируется отдельная QLIT,
 * у Quake II/III заменяется только содержимое секции карт освещения.
 */
#pragma once
#include "lighting.hpp"

namespace rse::bsp {
/// Возвращает пустой результат при отсутствии видимых локальных источников.
inline Bytes convert(View source){
    World world(source);
    auto lamps=sources(world);
    if(lamps.empty() || !world.samples)return {};
    Bytes rgb(world.samples*3);
    auto data=source.data()+world.lightOffset;
    if(world.version==29){
        for(size_t i=0;i<rgb.size();++i)rgb[i]=data[i/3];
    }else std::copy_n(data,rgb.size(),rgb.begin());
    if(!illuminate(world,lamps,rgb))return {};
    if(world.version==29){
        Bytes lit={'Q','L','I','T',1,0,0,0};
        mesh::extend(lit,rgb);
        return lit;
    }
    Bytes map(source.begin(),source.end());
    std::copy(rgb.begin(),rgb.end(),map.data()+world.lightOffset);
    return map;
}
}
