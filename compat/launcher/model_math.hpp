/**
 * Общая геометрия анимированных участков MD2 и MD3.
 * Оценивает площадь и точку на дуге с ограничением отклонения от хорды.
 */
#pragma once
#include "model_data.hpp"
#include <algorithm>
#include <cmath>

namespace rse::mesh {
inline float dot(Vec a,Vec b) { return a.x*b.x+a.y*b.y+a.z*b.z; }
inline Vec cross(Vec a,Vec b) { return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x}; }
inline float length(Vec a) { return std::sqrt(dot(a,a)); }
inline Vec unit(Vec a) { return a*(1.f/std::max(1e-8f,length(a))); }
inline Vec area(const Face& f,const std::vector<Vertex>& pose) {
    auto a=pose[f[0].vertex].point;
    return cross(pose[f[1].vertex].point-a,pose[f[2].vertex].point-a);
}
inline Vertex midpoint(Vertex a,Vertex b) {
    auto edge=b.point-a.point;
    auto offset=(b.normal*dot(edge,b.normal)-a.normal*dot(edge,a.normal))*.125f;
    // На округлой поверхности нормали на концах хорды почти симметричны.
    // Для неё берём высоту круговой дуги. При несогласованных нормалях
    // сохраняем прежнюю интерполяцию по касательным плоскостям.
    const float span=length(edge);
    const float cosine=std::clamp(dot(a.normal,b.normal),0.f,1.f);
    const float halfCos=std::sqrt((1.f+cosine)*.5f);
    const Vec normal=unit(a.normal+b.normal);
    const float asymmetry=std::abs(dot(edge,normal))/std::max(span,1e-8f);
    const float confidence=std::clamp(1.f-asymmetry*5.f,0.f,1.f);
    const float height=dot(edge,b.normal-a.normal)/(4.f*(1.f+halfCos));
    offset=offset+(normal*height-offset)*confidence;
    auto limit=std::min(span*.14f,.75f);
    auto shift=offset*std::min(1.f,limit/std::max(length(offset),1e-8f));
    return {(a.point+b.point)*.5f+shift,normal};
}
}
