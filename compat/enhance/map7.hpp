/**
 * Адаптер DirectDraw для расчёта карт на копии загружаемой поверхности.
 * Сохраняет разрядность RGB565, ARGB1555, ARGB4444 и исходное выравнивание.
 */
#pragma once
#include "texture_material.hpp"
#include "texture_scale4.hpp"
#include "settings.hpp"
#include "../frame_clock.hpp"
namespace rse::maps {
/// Обновляет изменяемую карту без повторного вывода сети на каждом кадре.
/// Интерполяция по центрам пикселей сохраняет размер уже созданного ресурса HAL.
inline Image linear4(const Image& src,unsigned w,unsigned h){
    Image rows(w*h*4),out(w*h*16);
    auto blend=[](unsigned a,unsigned b,unsigned t){
        constexpr unsigned mask=0x00ff00ff;
        auto pair=[t](unsigned x,unsigned y){
            return (((x&mask)*(8-t)+(y&mask)*t+0x00040004)>>3)&mask;
        };
        return pair(a,b)|(pair(a>>8,b>>8)<<8);
    };
    for(unsigned x=0;x<w*4;++x){
        unsigned u=x*2+5,l=u<8?0:u/8-1,r=(u/8<w?u/8:w-1);
        for(unsigned y=0;y<h;++y)
            rows[y*w*4+x]=blend(src[y*w+l],src[y*w+r],u%8);
    }
    for(unsigned y=0;y<h*4;++y){
        unsigned v=y*2+5,a=v<8?0:v/8-1,b=(v/8<h?v/8:h-1);
        for(unsigned x=0;x<w*4;++x)
            out[y*w*4+x]=blend(rows[a*w*4+x],rows[b*w*4+x],v%8);
    }
    return out;
}
/// Возвращает true только при готовности полной копии для transferMip.
inline bool prepare7(std::vector<BYTE>& dst,const BYTE* src,unsigned w,unsigned h,unsigned pitch,unsigned format,bool super=false,bool resident=false){
    if((!super && enhance::texturesOnly) || !enhance::textureCache() || !src || w<16 || h<16 || w>512 || h>512 ||
       (w&(w-1)) || (h&(h-1)) || format<21 || format>26 || format==24)return false;
    unsigned bytes=format<=22?4:2;
    if(pitch<w*bytes || pitch>4096)return false;
    try{
        // Повторные передачи небольших тайлов встречаются и внутри кадра.
        // Сравнение всех байтов исключает возврат старой версии после записи.
        struct Tile { std::vector<BYTE> source,result; unsigned width{},height{},format{};  };
        static thread_local Tile cache[64],large[12];
        static thread_local unsigned next{};
        unsigned length=pitch*h;
        const bool reusable=super ? length<=262144 : length<=65536;
        auto* slot=&cache[(reinterpret_cast<size_t>(src)>>6)%64];
        // Адреса DirectDraw выровнены по страницам и часто переиспользуются.
        // Для увеличенных карт сравниваем содержимое в пределах отдельного бюджета.
        if(super){
            slot=&large[next%12];
            for(auto& item:large){
                if(item.width==w && item.height==h && item.format==format &&
                   item.source.size()==length && !std::memcmp(src,item.source.data(),length)){
                    dst=item.result;
                    return true;
                }
            }
            if(reusable && !resident)++next;
        }else if(reusable && slot->width==w && slot->height==h && slot->format==format &&
                 slot->source.size()==length && !std::memcmp(src,slot->source.data(),length)){
            dst=slot->result;
            return true;
        }
        dst.assign(src,src+length);
        Image image(w*h);
        unsigned b=format==26?4:5,g=format==23?6:b;
        unsigned mask=(1u<<b)-1,green=(1u<<g)-1;
        for(unsigned j=0;j<h;++j)for(unsigned i=0;i<w;++i){
            unsigned raw=0;
            std::memcpy(&raw,src+j*pitch+i*bytes,bytes);
            unsigned alpha=format==25?(raw>>15)*255:format==26?(raw>>12)*17:255;
            image[j*w+i]=bytes==4?(format==22?raw|0xff000000:raw):
                (alpha<<24)|((((raw>>(b+g))&mask)*255/mask)<<16)|
                ((((raw>>b)&green)*255/green)<<8)|((raw&mask)*255/mask);
        }
        const unsigned sourceWidth=w,sourceHeight=h;
        if(super){
            if(!resident)terrain(image,w,h);
            image=resident ? linear4(image,w,h) : scale4::expand(image,w,h,true,false,enhance::surfaceCNN(),enhance::texturesOnly);
            if(image.empty())return false;
            w*=4; h*=4; pitch=w*bytes;
            dst.resize(pitch*h);
        }
        bake(image,w,h);
        for(unsigned j=0;j<h;++j)for(unsigned i=0;i<w;++i){
            unsigned c=image[j*w+i];
            if(!super && (c>>24)!=255)continue;
            auto* ptr=dst.data()+j*pitch+i*bytes;
            unsigned raw=bytes==4?c:(format==25?0x8000u:format==26?0xf000u:0u)|
                (((((c>>16)&255)*mask+127)/255)<<(b+g))|
                (((((c>>8)&255)*green+127)/255)<<b)|(((c&255)*mask+127)/255);
            std::memcpy(ptr,&raw,format==22?3:bytes);
        }
        if(reusable && !(super && resident)){
            Tile replacement;
            replacement.source.assign(src,src+length);
            replacement.result=dst;
            replacement.width=sourceWidth;
            replacement.height=sourceHeight;
            replacement.format=format;
            *slot=std::move(replacement);
        }
        static thread_local unsigned count{};
        ++count;
        if((count&(count-1))==0)mode("Map7",count,format,S_OK);
        return true;
    }catch(const std::bad_alloc&){mode("Map7",w,h,E_OUTOFMEMORY);return false;}
}
}
