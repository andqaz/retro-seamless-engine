/**
 * Реконструкция непрозрачных карт BGRA на CPU для старых Direct3D.
 * Использует те же веса 5×5, что и OpenGL. Фоновая задача получает
 * только копию пикселей и не обращается к устройству игры.
 */
#pragma once
#include <array>
#include <algorithm>
#include <cmath>
#include <vector>
namespace rse::pixel {
namespace wide {
#include <world_wide.inc>
}
using Pixels=std::vector<unsigned>;
namespace detail {
template<size_t N,size_t M>
inline auto layer(const std::array<float,N>& input,const float (&w)[M][N],const float (&b)[M]){
    std::array<float,M> result{};
    for(size_t i=0;i<M;++i){
        float sum=b[i];
        for(size_t j=0;j<N;++j)sum+=input[j]*w[i][j];
        result[i]=M==4?sum:(std::max)(sum,0.f);
    }
    return result;
}
inline auto infer(const std::array<float,25>& patch){
    using namespace wide;
    return layer(layer(layer(patch,w0,b0),w2,b2),w4,b4);
}
}
/// Возвращает уровень 2× с исходным средним тоном. Вход проверяет адаптер.
inline Pixels expand(const Pixels& src,unsigned w,unsigned h){
    const auto zero=detail::infer({});
    Pixels result(w*h*4);
    std::vector<float> y(w*h);
    for(unsigned i=0;i<w*h;++i){
        unsigned c=src[i];
        y[i]=(.299f*((c>>16)&255)+.587f*((c>>8)&255)+.114f*(c&255))/255.f;
    }
    for(unsigned j=0;j<h;++j)for(unsigned i=0;i<w;++i){
        unsigned at=j*w+i;
        std::array<float,25> patch{};
        float lo=0,hi=0;
        for(unsigned k=0;k<25;++k){
            unsigned col=(i+w+k%5-2)%w,row=(j+h+k/5-2)%h;
            float d=(src[row*w+col]>>24)==255?y[row*w+col]-y[at]:0.f;
            patch[k]=d;
            lo=(std::min)(lo,d);
            hi=(std::max)(hi,d);
        }
        std::array<float,4> delta{};
        if((src[at]>>24)==255 && hi-lo>.008f){
            auto r=detail::infer(patch);
            float mean=0;
            for(int k=0;k<4;++k)mean+=(r[k]-zero[k])*.25f;
            for(int k=0;k<4;++k)delta[k]=std::clamp(r[k]-zero[k]-mean,lo*.55f,hi*.55f);
        }
        for(unsigned k=0;k<4;++k){
            unsigned c=src[at]&0xff000000;
            int offset=int(std::round(delta[k]*255.f));
            for(int shift:{0,8,16})c|=unsigned(std::clamp(int((src[at]>>shift)&255)+offset,0,255))<<shift;
            result[(2*j+k/2)*2*w+2*i+k%2]=c;
        }
    }
    return result;
}
}
