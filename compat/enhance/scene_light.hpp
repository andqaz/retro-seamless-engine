/**
 * Параметры сцены для фиксированного конвейера Direct3D 7/9Ex и 8.
 * Работает с источниками движка до растеризации, сохраняя конус и направление.
 */
#pragma once
#include <windows.h>
#include <cstdlib>
namespace rse::scene {
/// Читает долю интенсивности один раз на процесс для каждого параметра.
inline float strength(const char* name){
    char text[8]{};
    auto length=GetEnvironmentVariableA(name,text,sizeof(text));
    if(!length || length>=sizeof(text))return 0.f;
    const int percent=std::atoi(text);
    return percent>0 && percent<=100 ? percent*.01f:0.f;
}
inline const float light=strength("RSE_RTS_LIGHT");
inline const float relief=strength("RSE_RTS_MATERIAL");

/// Готовит локальный свет для освещения вершин по нормалям игры.
/// Не трогает солнечный свет, бесцветные выключенные лампы и дальность отсечения.
template<class Light> Light illuminate(Light source){
    constexpr int directional=3; // D3DLIGHT_DIRECTIONAL в D3D8 и D3D9.
    if(light<=0 || source.Type==directional || !(source.Range>0))return source;
    auto& c=source.Diffuse;
    const float y=.299f*c.r+.587f*c.g+.114f*c.b;
    if(!(y>0))return source;
    const auto channel=[y](float v){
        const float value=v+light*(.55f*v+.28f*(v-y));
        return value>0?value:0.f;
    };
    c.r=channel(c.r);
    c.g=channel(c.g);
    c.b=channel(c.b);
    return source;
}
}
