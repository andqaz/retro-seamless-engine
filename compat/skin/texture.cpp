/**
 * Автономная реконструкция карт цвета RSE 2× для конвертера моделей.
 * Читает RST1 (ширина, высота, RGBA8), не интерполирует маски.
 * Использует общую сеть для каналов и ограничивает локальный контраст яркости.
 */
#include "catalog.hpp"
#include <execution>
#include <numeric>

namespace rse::skin {
namespace {
#include "texture_weights.inc"
template<size_t N, size_t M>
std::array<float,M> layer(const std::array<float,N>& input,const float (&w)[M][N],
                          const float (&bias)[M],bool activate=true) {
    std::array<float,M> result{};
    for(size_t i=0;i<M;++i) {
        float value=bias[i];
        for(size_t j=0;j<N;++j)value+=w[i][j]*input[j];
        result[i]=activate?std::max(value,0.f):value;
    }
    return result;
}
auto predict(const std::array<float,25>& patch) {
    return layer(layer(layer(patch,w0,b0),w2,b2),w4,b4,false);
}
const auto black=predict({});
using Patch=std::array<float,25>;
auto reconstructChannel(const Patch& patch) {
    auto output=predict(patch);
    float mean=0,peak=0,range=0;
    for(size_t i=0;i<4;++i) {
        output[i]=(output[i]-black[i])*255.f;
        mean+=output[i]*.25f;
    }
    for(float x:patch)range=std::max(range,std::abs(x)*255.f);
    for(float& x:output) {
        x-=mean;
        peak=std::max(peak,std::abs(x));
    }
    float scale=std::min(1.f,.55f*range/std::max(peak,1.e-6f));
    for(float& x:output)x*=scale;
    return output;
}
// Ограничиваем усиление мелких складок на коже и ткани. Контрастные границы
// островов UV не должны оставлять светлый ореол на соседней поверхности.
float relief(const Patch& lum) {
    float sum=0,weight=0;
    for(int i=0;i<25;++i) {
        const float d=lum[i]*255.f;
        const float k=(std::abs(i/5-2)+std::abs(i%5-2)<=1?2.f:1.f)/(1.f+d*d/900.f);
        sum+=k*d;
        weight+=k;
    }
    // На плоских участках палитры и мелком шуме ослабляем микроконтраст.
    float dx=0,dy=0,energy=0;
    for(int y=1;y<4;++y)for(int x=1;x<4;++x) {
        int i=y*5+x;
        float gx=lum[i+1]-lum[i-1],gy=lum[i+5]-lum[i-5];
        dx+=gx;
        dy+=gy;
        energy+=gx*gx+gy*gy;
    }
    float coherent=(dx*dx+dy*dy)/(9.f*energy+.024f);
    return std::clamp(-(.12f+.45f*coherent)*sum/weight,-6.f,6.f);
}
}
Bytes texture2x(View src) {
    check(src.size()>=12 && !std::memcmp(src.data(),"RST1",4));
    const int w=read<int>(src,4),h=read<int>(src,8);
    check(w>0 && h>0 && w<=2048 && h<=2048 && src.size()==12+size_t(w)*h*4);
    Bytes out(12+size_t(w)*h*16);
    std::memcpy(out.data(),"RST1",4);
    put(out,4,w*2);
    put(out,8,h*2);
    std::vector<int> rows(h);
    std::iota(rows.begin(),rows.end(),0);
    std::for_each(std::execution::par,rows.begin(),rows.end(),[&](int y){
        for(int x=0;x<w;++x) {
            const auto center=src.data()+12+(y*w+x)*4;
            std::array<Patch,3> rgb{};
            Patch lum{};
            for(int i=0;i<25;++i) {
                int u=std::clamp(x+i%5-2,0,w-1),v=std::clamp(y+i/5-2,0,h-1);
                auto neighbor=src.data()+12+(v*w+u)*4;
                if(!center[3] || neighbor[3]!=center[3])continue;
                for(int c=0;c<3;++c)rgb[c][i]=float(neighbor[c]-center[c])/255.f;
                lum[i]=.2126f*rgb[0][i]+.7152f*rgb[1][i]+.0722f*rgb[2][i];
            }
            float detail=relief(lum);
            for(int c=0;c<3;++c) {
                auto delta=reconstructChannel(rgb[c]);
                for(int j=0;j<4;++j) {
                    auto pixel=out.data()+12+4*((2*y+j/2)*2*w+2*x+j%2);
                    pixel[c]=uint8_t(std::clamp(std::lround(center[c]+delta[j]+detail),0L,255L));
                    pixel[3]=center[3];
                }
            }
        }
    });
    return out;
}
}
