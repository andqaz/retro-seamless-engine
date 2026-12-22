/**
 * Обработка материалов TGA в исходном разрешении при создании кеша.
 * Фильтрует яркость без изменения альфа-канала, палитры, размеров и UV.
 */
#include "catalog.hpp"

namespace rse::skin {
bool enhanceMaterial(Bytes& data) {
    auto w=read<uint16_t>(data,12),h=read<uint16_t>(data,14);
    unsigned step=read<uint8_t>(data,16)/8;
    if(data[1] || data[2]!=2 || (step!=2 && step!=3 && step!=4) || data[16]!=step*8 || w<5 || h<5)return false;
    size_t start=18+data[0];
    auto pixels=slice(data,start,size_t(w)*h*step);
    Bytes source(pixels.begin(),pixels.end());
    auto color=[&](size_t i){
        if(step==2) {
            int v=read<uint16_t>(source,i);
            return std::array<int,4>{(v&31)*8,((v>>5)&31)*8,((v>>10)&31)*8,v>>15};
        }
        return std::array<int,4>{source[i],source[i+1],source[i+2],step==4?source[i+3]:255};
    };
    // Игра проверяет точный RGB до фильтрации. Защищаем также соседние
    // оттенки, чтобы округление при переводе в RGB555 не создало новых дыр.
    auto key=[](const auto& c){return c[0]>=224 && c[1]<=31 && c[2]>=224;};
    auto luma=[](auto c){return (c[0]+5*c[1]+2*c[2])/8;};
    const int stride=w*int(step);
    const int offsets[]={-int(step),int(step),-stride,stride};
    for(int y=2;y<h-2;++y)for(int x=2;x<w-2;++x) {
        size_t i=size_t(y)*stride+x*step;
        auto center=color(i);
        int light=luma(center);
        if(key(center) || light<8 || light>246 || (!center[3] && (data[17]&15)))continue;
        int sum=0;
        for(int offset:offsets)for(int radius:{1,2}) {
            auto neighbor=color(i+offset*radius);
            int delta=light-luma(neighbor);
            if(!key(neighbor) && neighbor[3]==center[3] && std::abs(delta)<72)sum+=delta;
        }
        int adjust=std::clamp(sum*(qualityLevel+2)/80,-13,13);
        if(step==2) {
            adjust=std::clamp(adjust/4,-1,1)*8;
            int v=center[3]<<15;
            for(int k=0;k<3;++k)v|=(std::clamp(center[k]+adjust,0,255)>>3)<<(5*k);
            put(data,start+i,uint16_t(v));
        } else for(int k=0;k<3;++k)data[start+i+k]=uint8_t(std::clamp(center[k]+adjust,0,255));
    }
    return !std::equal(source.begin(),source.end(),pixels.begin());
}
}
