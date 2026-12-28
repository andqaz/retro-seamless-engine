/**
 * Дескриптор ребра Studio для RSE Contour. Одинаковая нормализация
 * при разметке локальных MDL и подготовке сетки в клиенте GoldSrc.
 */
#pragma once
#include <array>
#include <algorithm>
#include <cmath>
namespace rse::contour {
using Features=std::array<float,11>;
/// Статистика окрестности внутри одной системы координат скелета.
struct Context {
    float count{},continuous{},planes{},cosines{};
    /// Добавляет один стык исходной сетки без учёта добавленных вершин.
    void observe(bool smooth,bool flat,float cosine){
        count+=1;
        continuous+=float(smooth);
        planes+=float(flat);
        cosines+=cosine;
    }
};
/// Описывает форму без привязки к порядку концов, имени файла и номеру кости.
inline Features describe(float a,float b,float cosine,float alignment,float length,
                         unsigned first,unsigned second,bool flat,const Context& context){
    float inv=1.f/std::max(1.f,context.count);
    return {a+b,std::abs(a-b),cosine,alignment,std::min(1.f,length/10.f),
            std::min(6u,std::min(first,second))/6.f,std::min(8u,std::max(first,second))/8.f,float(flat),
            context.continuous*inv,context.planes*inv,context.cosines*inv};
}
#ifndef RSE_CONTOUR_DATASET
/// Возвращает логит органической поверхности. Вычисляется один раз при загрузке.
inline float score(const Features& features){
    static constexpr float weights[]={
#include "contour_weights.inc"
    };
    constexpr size_t width=24,inputs=Features{}.size();
    static_assert(sizeof(weights)/sizeof(float)==width*(inputs+2)+1);
    float result=weights[width*(inputs+2)];
    for(size_t i=0;i<width;++i){
        float value=weights[width*inputs+i];
        for(size_t j=0;j<inputs;++j)value+=weights[i*inputs+j]*features[j];
        result+=std::max(0.f,value)*weights[width*(inputs+1)+i];
    }
    return result;
}
#endif
}
