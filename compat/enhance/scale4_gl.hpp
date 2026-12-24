/**
 * Подготавливает параметры нейросети 4× для GLSL 1.30 в кеше материалов.
 * Упаковка по четырём выходным нейронам соответствует scale4_gl.inc.
 */
#pragma once
#include "texture_scale4.hpp"
namespace rse::scale4 {
/// Возвращает параметры трёх линейных слоёв в порядке чтения шейдера.
inline auto coefficients(){
    std::array<float,3012*4> result{};
    size_t offset=0;
    auto append=[&](const auto& w,const auto& b){
        for(float value:b)result[offset++]=value;
        for(size_t i=0;i<std::size(w[0]);++i)
            for(const auto& row:w)result[offset++]=row[i];
    };
    append(detail::weight0,detail::bias0);
    append(detail::weight2,detail::bias2);
    append(detail::weight4,detail::bias4);
    return result;
}
}
