/**
 * Копирование и растяжение прямоугольников DirectDraw в форматах RGB565 и RGB32.
 * Цветовые ключи сравниваются в исходном формате пикселей. При частичном
 * обновлении активной цели сначала сохраняется содержимое буфера HAL.
 */
#include "overlay_alpha.hpp"
namespace rse7 {
bool valid(Surface *s, const RECT &r) {
    return r.left >= 0 && r.top >= 0 && r.left < r.right && r.top < r.bottom &&
           unsigned(r.right) <= s->width && unsigned(r.bottom) <= s->height;
}
RECT full(Surface *s) { return {0, 0, LONG(s->width), LONG(s->height)}; }
namespace {
bool inside(DWORD color, const DDCOLORKEY &key) {
    return color >= key.dwColorSpaceLowValue && color <= key.dwColorSpaceHighValue;
}
template <class Pixel>
void keyed(BYTE *dst, const BYTE *src, unsigned width, unsigned sw, const DDCOLORKEY *skip,
           const DDCOLORKEY *accept, unsigned offset, unsigned scaleWidth, unsigned weight) {
    auto *target = reinterpret_cast<Pixel *>(dst);
    auto *source = reinterpret_cast<const Pixel *>(src);
    for (unsigned x = 0; x < width; ++x) {
        const auto color = source[(x + offset) * sw / scaleWidth];
        if ((!skip || !inside(color, *skip)) && (!accept || inside(target[x], *accept)))
            target[x] = composite(color, target[x], weight);
    }
}
} // namespace
void blitRow(BYTE *row, const BYTE *source, unsigned width, unsigned sw, unsigned unit,
             const DDCOLORKEY *skip, const DDCOLORKEY *accept, unsigned offset, unsigned scaleWidth, unsigned weight) {
    if (!scaleWidth) scaleWidth = width;
    if (skip || accept || weight != 255) {
        if (unit == 1)
            keyed<BYTE>(row, source, width, sw, skip, accept, offset, scaleWidth, weight);
        else if (unit == 2)
            keyed<WORD>(row, source, width, sw, skip, accept, offset, scaleWidth, weight);
        else
            keyed<DWORD>(row, source, width, sw, skip, accept, offset, scaleWidth, weight);
    } else if (sw == scaleWidth)
        __movsb(row, source + offset * unit, width * unit);
    else
        for (unsigned x = 0; x < width; ++x)
            __movsb(row + x * unit, source + ((x + offset) * sw / scaleWidth) * unit, unit);
}
DDCOLORKEY *Surface::colorKey(DWORD mode) {
    switch (mode) {
    case DDCKEY_SRCBLT: return &sourceKey;
    case DDCKEY_DESTBLT: return &destKey;
    case DDCKEY_SRCOVERLAY: return &overlaySourceKey;
    case DDCKEY_DESTOVERLAY: return &overlayDestKey;
    default: return nullptr;
    }
}
HRESULT Surface::setKey(DWORD flags, const DDCOLORKEY *value) {
    const DWORD mode = flags & ~DDCKEY_COLORSPACE;
    auto *key = colorKey(mode);
    if (!key)
        return DDERR_INVALIDPARAMS;
    const auto &layer = draw->overlay;
    const bool redraw = layer.source &&
        ((mode == DDCKEY_SRCOVERLAY && this == layer.source && (layer.flags & DDOVER_KEYSRC)) ||
         (mode == DDCKEY_DESTOVERLAY && this == draw->primary && (layer.flags & DDOVER_KEYDEST)));
    if (redraw && (layer.source->locked || draw->primary->locked))
        return DDERR_SURFACEBUSY;
    const auto previousKey = *key;
    const DWORD previousKeys = keys;
    if (value) {
        auto range = *value;
        if (!(flags & DDCKEY_COLORSPACE))
            range.dwColorSpaceHighValue = range.dwColorSpaceLowValue;
        if (range.dwColorSpaceLowValue > range.dwColorSpaceHighValue)
            return DDERR_INVALIDPARAMS;
        *key = range;
        keys |= mode;
    } else
        keys &= ~mode;
    auto hr = redraw ? changed(draw->primary) : DD_OK;
    if (FAILED(hr)) {
        *key = previousKey;
        keys = previousKeys;
    }
    return hr;
}
HRESULT copy(Surface *dst, const RECT *area, Surface *src, const RECT *from, DWORD flags, DDBLTFX *fx) {
    if (dst->locked || (src && src->locked))
        return DDERR_SURFACEBUSY;
    if ((dst->format.dwFlags & DDPF_FOURCC) || (src && (src->format.dwFlags & DDPF_FOURCC)))
        return DDERR_UNSUPPORTED;
    constexpr DWORD srcFlags = DDBLT_KEYSRC | DDBLT_KEYSRCOVERRIDE;
    constexpr DWORD dstFlags = DDBLT_KEYDEST | DDBLT_KEYDESTOVERRIDE;
    if ((flags & srcFlags) == srcFlags || (flags & dstFlags) == dstFlags)
        return DDERR_INVALIDPARAMS;
    if ((flags & (srcFlags | dstFlags)) && (!src || (flags & DDBLT_COLORFILL)))
        return DDERR_INVALIDPARAMS;
    if ((flags & (DDBLT_KEYSRCOVERRIDE | DDBLT_KEYDESTOVERRIDE)) && (!fx || fx->dwSize != sizeof(*fx)))
        return DDERR_INVALIDPARAMS;
    if ((flags & DDBLT_KEYSRC) && !(src->keys & DDCKEY_SRCBLT))
        return DDERR_NOCOLORKEY;
    if ((flags & DDBLT_KEYDEST) && !(dst->keys & DDCKEY_DESTBLT))
        return DDERR_NOCOLORKEY;
    const auto *skip = flags & DDBLT_KEYSRC           ? &src->sourceKey
                       : flags & DDBLT_KEYSRCOVERRIDE ? &fx->ddckSrcColorkey
                                                      : nullptr;
    const auto *accept = flags & DDBLT_KEYDEST           ? &dst->destKey
                         : flags & DDBLT_KEYDESTOVERRIDE ? &fx->ddckDestColorkey
                                                         : nullptr;
    if (flags & ~(srcFlags | dstFlags | DDBLT_WAIT | DDBLT_COLORFILL | DDBLT_DONOTWAIT | DDBLT_ASYNC))
        return DDERR_UNSUPPORTED;
    RECT a = area ? *area : full(dst);
    const RGNDATA *clips;
    const auto clipResult = clipList(dst, &clips);
    if (FAILED(clipResult)) return clipResult;
    RECT bounds = full(dst), visible{};
    if (clips && a.left < a.right && a.top < a.bottom &&
        unsigned(a.right) - unsigned(a.left) <= 65535 && unsigned(a.bottom) - unsigned(a.top) <= 65535) {
        if (!IntersectRect(&visible, &a, &bounds)) return DD_OK;
    } else if (!valid(dst, a))
        return DDERR_INVALIDRECT;
    if (!clips) visible = a;
    if (!clips && !skip && !accept && !(flags & DDBLT_COLORFILL) && src && active && src == active->target &&
        dst == dst->draw->primary && !area && !from)
        return present(src);
    const unsigned unit = dst->format.dwRGBBitCount / 8;
    if (unit != 1 && unit != 2 && unit != 4)
        return DDERR_INVALIDPIXELFORMAT;
    RECT b{};
    if (flags & DDBLT_COLORFILL) {
        if (!fx || fx->dwSize != sizeof(*fx))
            return DDERR_INVALIDPARAMS;
    } else {
        if (!src || src == dst || unit != src->format.dwRGBBitCount / 8)
            return DDERR_INVALIDPARAMS;
        b = from ? *from : full(src);
        if (!valid(src, b))
            return DDERR_INVALIDRECT;
        if (active && src == active->target && !src->dirty) {
            auto hr = transfer(src, true);
            if (FAILED(hr))
                return hr;
        }
    }
    if (active && dst == active->target && (clips || area || skip || accept) && !dst->dirty) {
        auto hr = transfer(dst, true);
        if (FAILED(hr))
            return hr;
    }
    auto writeRect = [&](const RECT &r) {
      for (LONG y = r.top; y < r.bottom; ++y) {
        auto *row = dst->data + y * dst->pitch + r.left * unit;
        const unsigned width = r.right - r.left;
        if (flags & DDBLT_COLORFILL) {
            if (unit == 1)
                __stosb(row, BYTE(fx->dwFillColor), width);
            else if (unit == 4)
                __stosd(reinterpret_cast<DWORD *>(row), fx->dwFillColor, width);
            else
                __stosw(reinterpret_cast<WORD *>(row), WORD(fx->dwFillColor), width);
        } else {
            auto sy = b.top + (y - a.top) * (b.bottom - b.top) / (a.bottom - a.top);
            auto *source = src->data + sy * src->pitch + b.left * unit;
            const unsigned sw = b.right - b.left;
            blitRow(row, source, width, sw, unit, skip, accept, r.left - a.left, a.right - a.left);
        }
      }
    };
    if (!clips) {
        writeRect(visible);
    } else {
        const auto *regions = reinterpret_cast<const RECT *>(clips->Buffer);
        RECT part{};
        for (DWORD i = 0; i < clips->rdh.nCount; ++i)
            if (IntersectRect(&part, &visible, regions + i)) writeRect(part);
    }
    return changed(dst);
}
} // namespace rse7
