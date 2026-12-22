/**
 * Укладка весов моделей RSE 2× для фрагментного шейдера OpenGL.
 * Четыре выходных нейрона занимают один вектор. Нулевой отклик
 * вычисляется при компиляции и вычитается из последнего смещения.
 */
#pragma once
#include <array>
#include <cstddef>
#include <iterator>

namespace rse::material::network {
namespace world {
#include <world_weights.inc>
}
namespace wide {
#include <world_wide.inc>
}
namespace character {
#include <character_weights.inc>
}

/// Отклик скрытого слоя на однородный участок без цветовых перепадов.
template<size_t N,size_t M>
constexpr auto baseline(const std::array<float,N>& input,const float (&matrix)[M][N],
                        const float (&bias)[M]){
    std::array<float,M> output{};
    for(size_t i=0;i<M;++i){
        float v=bias[i];
        for(size_t j=0;j<N;++j)v+=matrix[i][j]*input[j];
        output[i]=v>0?v:0;
    }
    return output;
}

/// Порядок коэффициентов совпадает с блоками worldResidual в material_network.inc.
template<class A,class B,class C,class D,class E>
constexpr auto pack(const A& w0,const B& b0,const C& w2,const D& b2,const E& w4){
    const auto hidden=baseline(baseline(std::array<float,25>{},w0,b0),w2,b2);
    std::array<float,std::size(w0)*26+std::size(w2)*(1+std::size(w0))+4*(1+std::size(w2))> data{};
    size_t index=0;
    auto append=[&](const auto& matrix,const auto& bias){
        for(size_t i=0;i<std::size(matrix);i+=4){
            for(size_t k=0;k<4;++k)data[index++]=bias[i+k];
            for(size_t j=0;j<std::size(matrix[0]);++j)
                for(size_t k=0;k<4;++k)data[index++]=matrix[i+k][j];
        }
    };
    append(w0,b0);
    append(w2,b2);
    std::array<float,4> correction{};
    for(size_t i=0;i<4;++i)
        for(size_t j=0;j<hidden.size();++j)correction[i]-=w4[i][j]*hidden[j];
    append(w4,correction);
    return data;
}
inline constexpr auto weights=pack(world::w0,world::b0,world::w2,world::b2,world::w4);
inline constexpr auto characterWeights=pack(character::w0,character::b0,character::w2,character::b2,character::w4);
inline constexpr auto wideWeights=pack(wide::w0,wide::b0,wide::w2,wide::b2,wide::w4);
static_assert(wideWeights.size()==2241*4);
static_assert(weights.size()==737*4);
}
