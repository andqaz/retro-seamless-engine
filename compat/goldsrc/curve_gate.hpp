/**
 * Выбор выпуклых участков при подготовке Studio и BSP.
 * Веса встроены в модуль. Для повторных кадров сеть не вызывается.
 */
#pragma once
#include <algorithm>
#include <cmath>

namespace rse::curve {
/// Оценивает пару синусов наклона на концах хорды с учётом ошибки формы
/// и поддержки соседей. Порядок обхода не влияет на результат.
inline bool accepts(float a,float b,float residual,bool support,bool brush){
    static constexpr float weights[]={
#include "curve_weights.inc"
    };
    constexpr int width=16,inputs=5;
    static_assert(sizeof(weights)/sizeof(float)==width*(inputs+2)+1);
    if(!(a>0 && b>0 && a<.8f && b<.8f && residual>=0 && residual<.56f))return false;
    const float features[]={a+b,std::abs(a-b),residual,float(support),float(brush)};
    float score=weights[width*(inputs+2)];
    for(int i=0;i<width;++i){
        float value=weights[width*inputs+i];
        for(int j=0;j<inputs;++j)value+=features[j]*weights[i*inputs+j];
        score+=std::max(0.f,value)*weights[width*(inputs+1)+i];
    }
    return score>.4f;
}
/// Сравнивает нормали с ожидаемым углом в сечении гладкой поверхности.
inline bool studio(float a,float b,float cosine,bool supported){
    float expected=std::sqrt(std::max(0.f,(1-a*a)*(1-b*b)))-a*b;
    return accepts(a,b,std::abs(expected-cosine),supported,false);
}
/// Использует полууглы соседних панелей и относительное сужение.
inline bool panel(float a,float b,float taper,bool closed){
    if(std::abs(a-b)>.3f)return false;
    return accepts(std::sqrt(.5f*(1-a)),std::sqrt(.5f*(1-b)),taper,closed,true);
}
}
