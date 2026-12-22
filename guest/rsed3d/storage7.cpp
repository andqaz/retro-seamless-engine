/**
 * Разделяет бюджет памяти видеокарты и копии текстур в системной RAM.
 * HAL получает данные по требованию. При заполнении кеша освобождаются
 * только не привязанные к текущей сцене копии с сохранённым оригиналом.
 */
#include "legacy7.hpp"
#include "mip_transfer.hpp"

namespace rse7 {
DWORD availableVideoBytes() {
    DWORD free = videoBytes;
    for (auto *s : surfaces)
        if (s && !(s->caps & DDSCAPS_SYSTEMMEMORY))
            free -= s->pitch * s->height;
    return free;
}

HRESULT uploadTexture(Device *d, Surface *s, unsigned format) {
    auto upload = [&] {
        return transferMip(s->handle, s->width, s->height, 1, 0, format, s->data, s->pitch,
                           s->height, s->resident);
    };
    auto hr = upload();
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
