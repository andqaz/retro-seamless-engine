/**
 * Разделяет бюджет памяти видеокарты и копии текстур в системной RAM.
 * HAL получает данные по требованию. При заполнении кеша освобождаются
 * только не привязанные к текущей сцене копии с сохранённым оригиналом.
 */
#include "legacy7.hpp"
#include "mip_transfer.hpp"

#ifdef RSE_WIN32_LAYER
#include "../../compat/enhance/async_scale7.hpp"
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
    const bool updating=s->resident;
    if(s->scaledTexture && updating){
        const auto release=send(RD_FREE,s->handle);
        if(FAILED(release))return release;
        s->resident=false;
    }
    s->scaledTexture=false;
    scaling::reset(*s);
    if(updating)scaling::queue().slots[s->handle].skip=true;
    std::vector<BYTE> prepared;
    if(!rse::enhance::texturesOnly && rse::maps::prepare7(prepared,pixels,width,height,pitch,format))
        pixels=prepared.data();
#endif
    auto upload = [&] {
        return transferMip(s->handle,width,height,1,0,format,pixels,pitch,height,s->resident);
    };
    auto hr=upload();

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
