/**
 * Декодер сверхразрешения 4× для статических карт цвета.
 * Веса из train_scale4.py встроены в модуль. Предсказывает яркость 16 фаз
 * по окрестности 7×7, сохраняя цвет исходника и защищая прозрачные края.
 */
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>
#include <emmintrin.h>
#include "surface_cnn.hpp"

namespace rse::scale4 {
namespace detail {
#include "scale4_weights.inc"

template<size_t M,size_t N>
inline std::array<float,M> layer(const std::array<float,N>& x,const float (&w)[M][N],const float (&b)[M]){
    std::array<float,M> result{};
    for(size_t i=0;i<M;++i){
        __m128 sum=_mm_setzero_ps();
        for(size_t j=0;j+4<=N;j+=4)
            sum=_mm_add_ps(sum,_mm_mul_ps(_mm_loadu_ps(&x[j]),_mm_loadu_ps(&w[i][j])));
        sum=_mm_add_ps(sum,_mm_movehl_ps(sum,sum));
        float v=b[i]+_mm_cvtss_f32(_mm_add_ss(sum,_mm_shuffle_ps(sum,sum,1)));
        if constexpr(N%4==1)v+=w[i][N-1]*x[N-1];
        static_assert(N%4<=1);
        result[i]=M==16?v:(std::max)(0.f,v);
    }
    return result;
}

inline float value(unsigned c){
    return (.299f*(c&255)+.587f*((c>>8)&255)+.114f*((c>>16)&255));
}

inline auto phases(std::array<float,49> patch){
    const float center=patch[24];
    const auto range=std::minmax_element(patch.begin(),patch.end());
    const float span=*range.second-*range.first;
    if(span<1.f)return std::array<float,16>{};
    const float scale=(std::max)(.045f*255.f,span);
    for(auto& v:patch)v=(v-center)/scale;
    auto result=layer(layer(layer(patch,weight0,bias0),weight2,bias2),weight4,bias4);
    for(auto& v:result)v*=scale;
    return result;
}
}

/// Возвращает RGBA8 или BGRA8 в исходном порядке байтов, либо пустой буфер
/// при неверном размере. Игровые поверхности не изменяются.
inline std::vector<unsigned> expand(const std::vector<unsigned>& src,unsigned w,unsigned h,bool bgra=false,bool tile=false,bool cnn=true,bool clean=false){
    if(!w || !h || w>512 || h>512 || src.size()!=w*h)return {};
    std::vector<unsigned> dst(w*h*16);
    std::vector<float> brightness(w*h);
    for(size_t i=0;i<src.size();++i){
        unsigned c=src[i];
        if(bgra)c=((c&255)<<16)|(c&0xff00)|((c>>16)&255);
        brightness[i]=detail::value(c);
    }
    // Не смешиваем цвет прозрачных полей с признаками самого объекта.
    std::vector<surface_net::detail::Feature> surface;
    if(cnn && std::all_of(src.begin(),src.end(),[](unsigned c){return (c>>24)==255;}))
        surface=surface_net::infer(brightness,int(w),int(h),tile);
    for(unsigned y=0;y<h;++y)for(unsigned x=0;x<w;++x){
        const unsigned index=y*w+x;
        const float center=brightness[index];
        unsigned ids[49];
        std::array<float,49> patch{};
        bool solid=true;
        for(unsigned j=0;j<49;++j){
            unsigned u=surface_net::detail::coordinate(int(x)+int(j%7)-3,int(w),tile);
            unsigned v=surface_net::detail::coordinate(int(y)+int(j/7)-3,int(h),tile);
            ids[j]=u+v*w;
            bool opaque=(src[ids[j]]>>24)==255;
            solid&=opaque;
            patch[j]=opaque?brightness[ids[j]]:center;
        }
        // Оценка разброса по имеющейся окрестности до декодирования фаз.
        float soften=0;
        std::array<float,3> mean{};
        if(clean && solid){
            float l=0,square=0,gx=0,gy=0,alongX=0,alongY=0;
            for(int j=-2;j<=2;++j)for(int i=-2;i<=2;++i){
                const int pos=24+i+7*j;
                float value=patch[pos];
                l+=value*.04f;square+=value*value*.04f;
                if(i>-2)alongX+=std::abs(value-patch[pos-1]);
                if(j>-2)alongY+=std::abs(value-patch[pos-7]);
                gx+=i*value*.04f;gy+=j*value*.04f;
                for(int k=0;k<3;++k)mean[k]+=float((src[ids[pos]]>>(8*k))&255)*.04f;
            }
            float sigma=std::sqrt((std::max)(0.f,square-l*l));
            float slope=std::sqrt(gx*gx+gy*gy)/(1.275f+sigma);
            const float stripe=std::abs(alongX-alongY)/(2.55f+alongX+alongY);
            const float peak=std::clamp((std::abs(center-l)/(1.02f+sigma)-1.1f)/1.2f,0.f,1.f);
            soften=(.68f+.25f*peak)*std::clamp((.56f-stripe)/.34f,0.f,1.f)*std::clamp((37.f-sigma)/20.f,0.f,1.f)*
                std::clamp((1.1f-slope)/.58f,0.f,1.f)*std::clamp((47.f-std::abs(center-l))/25.f,0.f,1.f);
        }
        auto prediction=surface.empty()?detail::phases(patch):surface[index];
        for(unsigned k=0;k<16;++k){
            float dx=(float(k%4)-1.5f)*.25f,dy=(float(k/4)-1.5f)*.25f;
            unsigned a=dx<0?23:25,b=dy<0?17:31;
            unsigned q[]={24,a,b,a+b-24};
            float fx=std::abs(dx),fy=std::abs(dy);
            float weights[]={(1-fx)*(1-fy),fx*(1-fy),fy*(1-fx),fx*fy};
            float base=0,lo=center,hi=center;
            for(unsigned j=0;j<4;++j){
                float l=patch[q[j]];
                base+=weights[j]*l;
                lo=(std::min)(lo,l);
                hi=(std::max)(hi,l);
            }
            // Ограничение по соседям не позволяет сети рисовать кайму вокруг букв.
            float target=std::clamp((surface.empty()?center:base)+prediction[k],lo-1.f,hi+1.f);
            float correction=solid?.96f*(target-base):0.f;
            unsigned out=src[index]&0xff000000;
            for(int s:{0,8,16}){
                float channel=0;
                for(unsigned j=0;j<4;++j){
                    unsigned c=src[ids[q[j]]];
                    if((c>>24)!=255)c=src[index];
                    channel+=weights[j]*float((c>>s)&255);
                }
                channel+=correction;
                channel+=soften*std::clamp(mean[s/8]-channel,-32.f,32.f);
                out|=unsigned(std::clamp(channel+.5f,0.f,255.f))<<s;
            }
            dst[(4*y+k/4)*w*4+4*x+k%4]=solid?out:src[index];
        }
    }
    return dst;
}
}
