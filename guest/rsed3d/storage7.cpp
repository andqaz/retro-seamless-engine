/**
 * Разделяет бюджет памяти видеокарты и копии текстур в системной RAM.
 * HAL получает данные по требованию. При заполнении кеша освобождаются
 * только не привязанные к текущей сцене копии с сохранённым оригиналом.
 */
#include "legacy7.hpp"
#include "mip_transfer.hpp"

#ifdef RSE_WIN32_LAYER
#include "../../compat/enhance/map7.hpp"
#endif
namespace rse7 {
DWORD availableVideoBytes() {
    DWORD free = videoBytes;
    for (auto *s : surfaces)
        if (s && !(s->caps & DDSCAPS_SYSTEMMEMORY))
            free -= s->pitch * s->height;
    return free;
}

HRESULT uploadTexture(Device *d, Surface *s, unsigned format) {
    auto* pixels=s->data;
    unsigned width=s->width,height=s->height,pitch=s->pitch;
#ifdef RSE_WIN32_LAYER
    std::vector<BYTE> prepared;
    // Игра видит оригинальный размер. Для размещённых ресурсов масштаб
    // остаётся неизменным до RD_FREE, иначе HAL отвергнет обновление.
    if(!s->resident){
        s->scaledTexture=false;
        if(rse::enhance::textureCache() && rse::enhance::upscaleEnabled() && (format==23 || format==22 || format==21) &&
           width>=32 && height>=32 && width<=256 && height<=256 &&
           !(width&(width-1)) && !(height&(height-1))){
            // В ARGB могут храниться и полностью непрозрачные материалы.
            bool opaque=true;
            if(format==21){
                if(!pixels || pitch<width*4)return DDERR_INVALIDPARAMS;
                for(unsigned y=0;y<height && opaque;++y)
                    for(unsigned x=0;x<width;++x)
                        if(pixels[y*pitch+x*4+3]!=255){opaque=false;break;}
            }
            unsigned used=0;
            for(auto* other:surfaces)
                if(other && other->resident && other->scaledTexture)used+=other->pitch*other->height*16;
            s->scaledTexture=opaque && used+pitch*height*16<=12u*1024*1024;
        }
    }
    if(rse::maps::prepare7(prepared,pixels,width,height,pitch,format,s->scaledTexture)){
        pixels=prepared.data();
        if(s->scaledTexture){
            width*=4; height*=4; pitch=width*(format==23?2:4);
        }
    }else if(s->scaledTexture){
        if(s->resident)return DDERR_OUTOFMEMORY;
        s->scaledTexture=false;
    }
#endif
    auto upload = [&] {
        return transferMip(s->handle,width,height,1,0,format,pixels,pitch,height,s->resident);
    };
    auto hr=upload();
#ifdef RSE_WIN32_LAYER
    if(s->scaledTexture && SUCCEEDED(hr)){
        static thread_local unsigned count{};
        if(++count<=8)rse::mode("Scale4D7",width,height,S_OK);
    }
    if(s->scaledTexture && FAILED(hr) && !s->resident){
        s->scaledTexture=false;
        width=s->width; height=s->height; pitch=s->pitch; pixels=s->data;
        hr=upload();
    }
#endif
    if (hr != DDERR_OUTOFVIDEOMEMORY)
        return hr;
    for (auto *other : surfaces) {
        if (!other || !other->resident || other == s || !(other->caps & DDSCAPS_SYSTEMMEMORY))
            continue;
        bool bound = false;
        for (auto *slot : d->textures)
            bound |= slot == other;
        if (bound || FAILED(send(RD_FREE, other->handle)))
            continue;
        other->resident = false;
        hr = upload();
        if (hr != DDERR_OUTOFVIDEOMEMORY)
            break;
    }
    return hr;
}
} // namespace rse7
