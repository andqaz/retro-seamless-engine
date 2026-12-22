/**
 * Распаковка блоков BC1, BC2 и BC3 в цвет BGRA для кеша материалов.
 * Сохраняет исходное представление альфы, включая premultiplied DXT2/4.
 * Вызывается с проверенным размером поверхности и шагом строки блоков.
 */
#pragma once
#include <cstdint>
#include <cstring>
namespace rse::pixel {
/// Декодирует один блок 4×4 с отсечением последнего неполного mip-уровня.
inline void decodeBlock(const unsigned char* p,unsigned kind,unsigned* dest,unsigned stride,unsigned w,unsigned h){
    const auto rgb=p+(kind==1?0:8);
    auto word=[](const unsigned char* b){return unsigned(b[0])+256u*b[1];};
    auto expand565=[](unsigned x){
        unsigned r=x>>11,g=(x>>5)&63,b=x&31;
        return ((r*8+r/4)<<16)|((g*4+g/16)<<8)|(b*8+b/4);
    };
    unsigned a=word(rgb),b=word(rgb+2);
    const bool punch=kind==1 && a<=b;
    unsigned palette[4]={expand565(a),expand565(b)};
    for(unsigned shift:{0u,8u,16u}){
        unsigned x=(palette[0]>>shift)&255,y=(palette[1]>>shift)&255;
        palette[2]|=(punch?(x+y)/2:(2*x+y)/3)<<shift;
        palette[3]|=(punch?0:(x+2*y)/3)<<shift;
    }
    unsigned alpha[8]={p[0],p[1],0,0,0,0,0,255};
    uint64_t mask{};
    if(kind>=4){
        std::memcpy(&mask,p+2,6);
        unsigned steps=alpha[0]>alpha[1]?7:5;
        for(unsigned i=1;i<steps;++i)alpha[i+1]=((steps-i)*alpha[0]+i*alpha[1])/steps;
    }
    for(unsigned row=0;row<h;++row)for(unsigned col=0;col<w;++col){
        unsigned i=row*4+col,index=(rgb[4+row]>>(2*col))&3;
        unsigned opacity=punch && index==3?0:255;
        if(kind==2 || kind==3)opacity=17*((p[i/2]>>(4*(i%2)))&15);
        if(kind>=4)opacity=alpha[(mask>>(3*i))&7];
        dest[row*stride+col]=(opacity<<24)|palette[index];
    }
}
}
