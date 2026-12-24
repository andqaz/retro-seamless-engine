/**
 * Исполнение SurfaceNet при подготовке текстур Scale4.
 * Два буфера признаков переиспользуются между свёртками. Веса HWIO из
 * train_surface.py позволяют обрабатывать четыре канала за инструкцию SSE2.
 */
#pragma once
#include <algorithm>
#include <array>
#include <emmintrin.h>
#include <cmath>
#include <vector>

namespace rse::surface_net {
namespace detail {
#include "surface_weights.inc"
using Feature = std::array<float,16>;

struct Accumulator {
    __m128 a,b,c,d;
    explicit Accumulator(const float* bias)
        :a(_mm_loadu_ps(bias)),b(_mm_loadu_ps(bias+4)),
         c(_mm_loadu_ps(bias+8)),d(_mm_loadu_ps(bias+12)){}
    void add(float input,const float* weights){
        const auto x=_mm_set1_ps(input);
        a=_mm_add_ps(a,_mm_mul_ps(x,_mm_loadu_ps(weights)));
        b=_mm_add_ps(b,_mm_mul_ps(x,_mm_loadu_ps(weights+4)));
        c=_mm_add_ps(c,_mm_mul_ps(x,_mm_loadu_ps(weights+8)));
        d=_mm_add_ps(d,_mm_mul_ps(x,_mm_loadu_ps(weights+12)));
    }
    void mix(const Feature& src,const float* weights){
        for(unsigned i=0;i<16;++i)add(src[i],weights+i*16);
    }
    void store(Feature& out,bool relu=true)const{
        const auto zero=_mm_setzero_ps();
        _mm_storeu_ps(out.data(),relu?_mm_max_ps(zero,a):a);
        _mm_storeu_ps(out.data()+4,relu?_mm_max_ps(zero,b):b);
        _mm_storeu_ps(out.data()+8,relu?_mm_max_ps(zero,c):c);
        _mm_storeu_ps(out.data()+12,relu?_mm_max_ps(zero,d):d);
    }
};

// Края обычных атласов продолжаем последним текселем, бесшовные карты замыкаем.
inline int coordinate(int pos,int size,bool tile){
    if(tile)return pos<0?pos+size:(pos>=size?pos-size:pos);
    return std::clamp(pos,0,size-1);
}
}

/// Возвращает 16 поправок яркости в диапазоне входного сигнала 0…255
/// для каждого текселя. Требуются непрозрачная карта и размеры от 8 до 512.
inline std::vector<detail::Feature> infer(const std::vector<float>& luma,int w,int h,bool tile){
    using namespace detail;
    if(w<8 || h<8 || w>512 || h>512 || size_t(w*h)!=luma.size())return {};
    std::vector<Feature> src(luma.size()),dst(luma.size());
    // Нормировка по средней абсолютной высокочастотной составляющей
    // всей поверхности не даёт слабо контрастным материалам исчезнуть.
    std::vector<float> detailMap(luma.size());
    double energy=0.;
    for(int y=0;y<h;++y)for(int x=0;x<w;++x){
        float sum=0.f;
        int count=0;
        for(int i=0;i<9;++i){
            int u=x+i%3-1,v=y+i/3-1;
            if(!tile && (u<0 || v<0 || u>=w || v>=h))continue;
            sum+=luma[coordinate(v,h,tile)*w+coordinate(u,w,tile)];
            ++count;
        }
        detailMap[y*w+x]=luma[y*w+x]-sum/float(count);
        energy+=std::abs(detailMap[y*w+x]);
    }
    const float scale=(std::max)(.012f*255.f,float(energy/double(luma.size())));
    Feature pooled{};
    for(int y=0;y<h;++y)for(int x=0;x<w;++x){
        Accumulator acc(features_bias);
        for(int i=0;i<9;++i){
            int u=coordinate(x+i%3-1,w,tile),v=coordinate(y+i/3-1,h,tile);
            acc.add(detailMap[v*w+u]/scale,features_weight+16*i);
        }
        auto& pixel=src[y*w+x];
        acc.store(pixel);
        for(unsigned j=0;j<16;++j)pooled[j]+=pixel[j];
    }
    for(auto& value:pooled)value/=float(luma.size());
    Accumulator context(body_0_bias);
    context.mix(pooled,context_weight);
    Feature conditioned{};
    context.store(conditioned,false);
    const float* biases[]={conditioned.data(),body_1_bias,body_2_bias,body_3_bias};
    const float* weights[]={body_0_weight,body_1_weight,body_2_weight,body_3_weight};
    constexpr int dilation[]={1,2,3,1};
    for(int layer=0;layer<4;++layer){
        for(int y=0;y<h;++y)for(int x=0;x<w;++x){
            Accumulator acc(biases[layer]);
            for(int i=0;i<9;++i){
                int u=coordinate(x+(i%3-1)*dilation[layer],w,tile);
                int v=coordinate(y+(i/3-1)*dilation[layer],h,tile);
                acc.mix(src[v*w+u],weights[layer]+256*i);
            }
            auto& out=dst[y*w+x];
            acc.store(out);
            if(layer)for(unsigned j=0;j<16;++j)out[j]+=src[y*w+x][j];
        }
        src.swap(dst);
    }
    for(auto& pixel:src){
        Accumulator acc(head_bias);
        acc.mix(pixel,head_weight);
        acc.store(pixel,false);
        for(auto& value:pixel)value*=scale;
    }
    return src;
}
}
