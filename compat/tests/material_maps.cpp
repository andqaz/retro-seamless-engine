/**
 * Контрольный вывод карт материала из RGBA-уровня для галереи.
 * Читает ширину, высоту и пиксели из stdin, пишет три RGBA-слоя в stdout.
 * Использует тот же расчёт нормалей и цвета, что адаптеры игровых API.
 */
#include "../enhance/texture_material.hpp"
#include <cstdio>
#include <io.h>
#include <fcntl.h>

/// Возвращает ненулевой статус при неверном размере или ошибке потока.
int main(){
    _setmode(_fileno(stdin),_O_BINARY);
    _setmode(_fileno(stdout),_O_BINARY);
    unsigned w{},h{};
    if(fread(&w,4,1,stdin)!=1 || fread(&h,4,1,stdin)!=1 ||
       w<8 || h<8 || w>1024 || h>1024)return 1;
    rse::maps::Image pixels(w*h);
    if(fread(pixels.data(),4,pixels.size(),stdin)!=pixels.size())return 2;
    auto maps=rse::maps::derive(pixels,w,h);
    rse::maps::bake(pixels,w,h);
    for(unsigned layer=0;layer<3;++layer){
        if(layer)for(size_t i=0;i<maps.size();++i){
            auto m=maps[i];
            auto pack=[](float x,float y,float z){
                auto byte=[](float v){return unsigned(std::clamp(v,0.f,1.f)*255+.5f);};
                return byte(x)|(byte(y)<<8)|(byte(z)<<16)|0xff000000u;
            };
            pixels[i]=layer==1?pack(.5f+.5f*m.nx,.5f+.5f*m.ny,.5f+.5f*m.nz):pack(m.ao,m.roughness,m.metal);
        }
        if(fwrite(pixels.data(),4,pixels.size(),stdout)!=pixels.size())return 3;
    }
    return fflush(stdout)!=0;
}
