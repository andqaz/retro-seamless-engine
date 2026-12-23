/** Оценивает диффузный цвет и долю направленного отражения граней BSP.
 * Использует статистику палитры и подсказки из названий материалов.
 */
#pragma once
#include "floor_shadow.hpp"
namespace rse::studio::bsp {
struct SurfaceResponse {
    Point albedo;
    float gloss;
};

/// Оценивает материал по нормированному цвету и разбросу яркости текстуры.
inline SurfaceResponse surfaceResponse(std::string_view name,Point mean,float deviation){
    auto has=[name](std::string_view token){return name.find(token)!=name.npos;};
    const bool metal=has("metal") || has("steel") || has("chrome") || has("grate");
    const bool smooth=has("tile") || has("glass") || has("ceram") || has("panel");
    const bool porous=has("rock") || has("brick") || has("crete") || has("wood") || has("dirt");
    const float roughness=std::clamp(deviation*3.5f,0.f,1.f);
    float gloss=metal?.67f:smooth?.48f:porous?.06f:.30f;
    gloss*=1.f-.65f*roughness;
    float neutral=mean.x*.21f+mean.y*.72f+mean.z*.07f;
    auto channel=[=](float c){
        float pigment=neutral+1.62f*(c-neutral);
        return std::clamp(.032f+pigment*(.65f+.28f*c),.035f,.79f);
    };
    return {{channel(mean.x),channel(mean.y),channel(mean.z)},gloss};
}
}
