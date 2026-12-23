/**
 * Вторичный свет от освещённых стен BSP. Пятно создаётся источником
 * при запекании уровня, наследует его цвет и состояние. Вклад собирается
 * в координатах мира, без зависимости от положения наблюдателя.
 */
#pragma once
#include "floor_shadow.hpp"

namespace rse::studio::bsp {
/// Мягкая проекция от протяжённой поверхности и её относительная энергия.
struct BounceRay {
    Point direction{},color{};
    float intensity{};
};

struct WallPatch {
    Point center,normal;
    size_t source;
    float radius;
    Point albedo{1,1,1};
    /// Цвет переотражённого света с учётом поглощения поверхностью.
    Point reflected(const Lamp& lamp)const{
        return {lamp.color.x*albedo.x,lamp.color.y*albedo.y,lamp.color.z*albedo.z};
    }

    /// Доля рассеянной энергии в ячейке перед стеной. Рассчитывается
    /// при загрузке даже для погашенной лампы, чтобы её можно было включить.
    float irradiance(Point p,const Lamp& lamp)const{
        Point d=p-center;
        float depth=dot(d,normal);
        float r2=dot(d,d)/(radius*radius);
        if(depth<=0 || r2>=4.f)return 0;
        float fade=1.f-.25f*r2;
        float facing=depth/std::sqrt(dot(d,d)+radius*radius*.16f);
        return std::min(.18f,lamp.power*.0012f)*facing*fade*fade/(1.f+r2);
    }

    /// Возвращает направление от отражателя к опоре и вес в полутени.
    /// Виртуальный источник смещён в глубину за стену на радиус пятна.
    BounceRay sample(Point p,const Lamp& lamp) const {
        Point d=p-center;
        float depth=dot(d,normal);
        if(!lamp.enabled || depth<0 || depth>radius*1.8f || d.z>=-8)return {};
        Point across=d-normal*depth;
        across.z=0;
        float spread=radius*radius;
        float distance=(dot(across,across)+depth*depth*.55f+d.z*d.z*.30f)/spread;
        if(distance>=3)return {};
        float falloff=(1-distance/3)/(1+distance);
        float power=std::min(1.f,lamp.power*.009f)*falloff;
        Point outgoing=normal*(depth+radius*.82f)+across*.55f;
        float length=std::sqrt(dot(outgoing,outgoing));
        Point direction=outgoing*(1.f/std::max({1.f,length*.88f,-d.z}));
        return {direction,reflected(lamp),power};
    }
};

/// Усредняет видимые световые пятна, сохраняя суммарную энергию при
/// переключении одного из соседних светильников.
template<class Scene> BounceRay reflectedLight(const Scene& scene,Point p){
    BounceRay result;
    for(const auto& patch:scene.patches){
        auto ray=patch.sample(p,scene.lights[patch.source]);
        if(ray.intensity<=.002f || !scene.visible(p,patch.center))continue;
        result.direction=result.direction+ray.direction*ray.intensity;
        result.color=result.color+ray.color*ray.intensity;
        result.intensity+=ray.intensity;
    }
    if(result.intensity>0){
        result.direction=result.direction*(1/result.intensity);
        result.color=result.color*(1/result.intensity);
        result.intensity=std::min(1.f,1.6f*result.intensity);
    }
    return result;
}
}
