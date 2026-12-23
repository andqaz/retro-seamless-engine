/** Оценка вероятности свечения по 24 признакам палитры BSP при загрузке карты.
 * Порядок входов соответствует compat/tools/train_emission.py.
 */
#pragma once
#include "emission_weights.hpp"
#include <array>
#include <cmath>
#include <algorithm>
namespace rse::studio::bsp {
struct EmissionFeatures {
    std::array<float,24> x{};
    float innerCount{},count{},v2{},c1{},c2{};
    /// Принимает один цвет палитры в диапазоне 0..255.
    void add(float r,float g,float b,bool inner){
        float v=std::max({r,g,b}),c=v-std::min({r,g,b});
        ++x[int(v)/32];++count;
        x[8]+=c>48;x[9]+=c>100;x[10]+=v>240;x[11]+=v<16;
        v2+=v*v;c1+=c;c2+=c*c;x[14]+=b>r && b>g;x[15]+=v;
        float normalized=v/255.f;
        innerCount+=inner;
        x[inner?16:17]+=normalized;
        x[inner?18:19]+=v>=190;
        x[20]+=v>=220;x[21]+=c>70;
        x[22]+=normalized*normalized*normalized*normalized;
        x[23]+=v>160 && c>60;
    }
    /// Оценка MLP на гистограмме и статистике яркости и насыщенности.
    float score()const{
        if(!count)return 0;
        auto a=x;
        for(auto& value:a)value/=count;
        a[12]=std::sqrt(std::max(0.f,v2/count-a[15]*a[15]))/128;
        a[13]=std::sqrt(std::max(0.f,c2/count-(c1/count)*(c1/count)))/128;
        a[15]/=255;
        for(int i=16;i<20;++i)a[i]=x[i]/std::max(1.f,i%2?count-innerCount:innerCount);
        float logit=outputEmission[12];
        for(int i=0;i<12;++i){
            auto weights=hiddenEmission+25*i;
            float sum=weights[24];
            for(int j=0;j<24;++j)sum+=weights[j]*a[j];
            logit+=outputEmission[i]*std::tanh(sum);
        }
        return 1.f/(1.f+std::exp(-logit));
    }
};
}
