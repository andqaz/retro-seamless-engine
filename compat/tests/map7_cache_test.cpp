/**
 * Проверяет кэш DirectDraw 7 и обновление изменяемой карты без старых пикселей.
 * Запускается отдельным процессом с настройками текстур из окружения.
 */
#define NOMINMAX
#include "../enhance/map7.hpp"
#include <cstdio>

int main(){
    SetEnvironmentVariableA("RSE_TEXTURE_CACHE","1");
    SetEnvironmentVariableA("RSE_SURFACE_CNN","1");
    rse::enhance::texturesOnly=true;
    for(unsigned w:{64u,128u,256u}){
        std::vector<BYTE> src(w*w*4,255),dst;
        for(unsigned i=0;i<src.size();i+=4)src[i]=BYTE(i>>3);
        auto prepare=[&](bool resident){
            return rse::maps::prepare7(dst,src.data(),w,w,w*4,21,true,resident);
        };
        if(!prepare(false) || dst.size()!=src.size()*16)return 1;
        auto first=dst;
        if(!prepare(true) || dst!=first)return 2;
        src[0]=255;
        if(!prepare(true) || dst.front()!=255 || dst==first)return 3;
        src[0]=0;
        if(!prepare(true) || dst!=first)return 4;
        if(rse::maps::prepare7(dst,src.data(),w,w,w*4,21,false))return 5;
    }
    std::puts("DirectDraw cache OK");
}
