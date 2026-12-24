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
/// Возвращает true только при готовности полной копии для transferMip.
inline bool prepare7(std::vector<BYTE>& dst,const BYTE* src,unsigned w,unsigned h,unsigned pitch,unsigned format,bool super=false){
    if(!enhance::textureCache() || !src || w<16 || h<16 || w>512 || h>512 ||
       (w&(w-1)) || (h&(h-1)) || format<21 || format>26 || format==24)return false;
    unsigned bytes=format<=22?4:2;
    if(pitch<w*bytes || pitch>4096)return false;
    try{
        // Повторные передачи небольших тайлов встречаются и внутри кадра.
        // Сравнение всех байтов исключает возврат старой версии после записи.
        struct Tile { std::vector<BYTE> source,result; unsigned width{},height{},format{}; bool scaled{}; };
        static thread_local Tile cache[64];
        unsigned length=pitch*h;
        auto& tile=cache[(reinterpret_cast<size_t>(src)>>6)%64];
        const bool reusable=length<=65536;
        if(reusable && tile.scaled==super && tile.width==w && tile.height==h && tile.format==format &&
           tile.source.size()==length && !std::memcmp(src,tile.source.data(),length)){
            dst=tile.result;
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
            image=scale4::expand(image,w,h,true,false,enhance::surfaceCNN(),enhance::texturesOnly);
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
        if(reusable){
            Tile replacement;
            replacement.source.assign(src,src+length);
            replacement.result=dst;
            replacement.scaled=super;
            replacement.width=sourceWidth;
            replacement.height=sourceHeight;
            replacement.format=format;
            tile=std::move(replacement);
        }
        static thread_local unsigned count{};
        ++count;
        if((count&(count-1))==0)mode("Map7",count,format,S_OK);
        return true;
    }catch(const std::bad_alloc&){mode("Map7",w,h,E_OUTOFMEMORY);return false;}
}
}
