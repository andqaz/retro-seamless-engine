/**
 * Общие правила выбора масштаба освещения в D3D и OpenGL.
 * Ноль отключает генерацию mip-уровней для пиксельного режима и пустого профиля.
 */
#pragma once
#include <cmath>

namespace rse::enhance {
/// Возвращает базовый LOD для семи уменьшенных уровней исходного кадра.
inline float environmentLod(unsigned width,unsigned height,float light,float surface,
                             float glow,float atmosphere,int reconstruction) {
    if(width<128 || height<128 || reconstruction==3 || light+surface+glow+atmosphere<=0)return 0;
    return std::fmax(1.f,std::fmin(2.f,1.5f+std::log2(height/1080.f)));
}
}
