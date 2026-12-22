/**
 * Постоянная и попиксельная прозрачность оверлея DirectDraw. Работает с исходными
 * каналами RGB565 и XRGB8888 после проверки цветовых ключей и декодирования YUV.
 */
#pragma once
#include "legacy7.hpp"

namespace rse7 {
constexpr DWORD sourceAlpha = DDOVER_ALPHASRCCONSTOVERRIDE;
constexpr DWORD destAlpha = DDOVER_ALPHADESTCONSTOVERRIDE;
constexpr DWORD alphaFlags = DDOVER_ALPHASRC | sourceAlpha | destAlpha | DDOVER_ALPHASRCNEG | DDOVER_ALPHADESTNEG;

/// Проверяет разрядность константы и приводит её к весу источника от 0 до 255.
inline HRESULT overlayWeight(DWORD flags, const DDOVERLAYFX *fx, DWORD bits, unsigned &weight) {
    weight = 255;
    if (!(flags & alphaFlags)) return DD_OK;
    if (bits == 8) return DDERR_UNSUPPORTED;
    if (flags & DDOVER_ALPHASRC)
        return (flags & (sourceAlpha | destAlpha | DDOVER_ALPHADESTNEG)) ? DDERR_INVALIDPARAMS : DD_OK;
    const bool source = (flags & sourceAlpha) != 0;
    if (!fx || fx->dwSize != sizeof(*fx) || source == ((flags & destAlpha) != 0) ||
        (flags & (source ? DDOVER_ALPHADESTNEG : DDOVER_ALPHASRCNEG)))
        return DDERR_INVALIDPARAMS;
    const DWORD depth = source ? fx->dwAlphaSrcConstBitDepth : fx->dwAlphaDestConstBitDepth;
    const DWORD value = source ? fx->dwAlphaSrcConst : fx->dwAlphaDestConst;
    if (depth != 2 && depth != 4 && depth != 8) return DDERR_INVALIDPARAMS;
    const unsigned limit = (1u << depth) - 1;
    if (value > limit) return DDERR_INVALIDPARAMS;
    weight = value * 255 / limit;
    if (source == bool(flags & (DDOVER_ALPHASRCNEG | DDOVER_ALPHADESTNEG)))
        weight = 255 - weight;
    return DD_OK;
}

/// Смешивает в точности буфера назначения без промежуточного округления каналов.
template<class Pixel> Pixel composite(Pixel src, Pixel dst, unsigned weight) {
    if (weight == 255) return src;
    if (!weight) return dst;
    auto channel = [&](unsigned shift, unsigned mask) {
        return ((((src >> shift) & mask) * weight + ((dst >> shift) & mask) * (255 - weight) + 127)
                 / 255) << shift;
    };
    if constexpr (sizeof(Pixel) == 2)
        return WORD(channel(11, 31) | channel(5, 63) | channel(0, 31));
    return Pixel(channel(16, 255) | channel(8, 255) | channel(0, 255));
}
/// Преобразует ARGB в цвет экрана, проверяя ключи в исходном формате
/// до пересчёта каналов. Выборка учитывает начало видимой части растяжения.
template<class Pixel>
void argbRow(BYTE *dst, const BYTE *src, const Overlay &layer, unsigned count, unsigned offset,
             unsigned width, const DDCOLORKEY *skip, const DDCOLORKEY *accept) {
    const auto &format = layer.source->format;
    const auto &rect = layer.from;
    auto *out = reinterpret_cast<Pixel *>(dst);
    const unsigned span = rect.right - rect.left;
    auto expand5 = [](unsigned v) { return (v << 3) | (v >> 2); };
    for (unsigned x = 0; x < count; ++x) {
        if (accept && (out[x] < accept->dwColorSpaceLowValue || out[x] > accept->dwColorSpaceHighValue))
            continue;
        const unsigned index = rect.left + (offset + x) * span / width;
        const DWORD value = format.dwRGBBitCount == 32 ? reinterpret_cast<const DWORD *>(src)[index]
                                                        : reinterpret_cast<const WORD *>(src)[index];
        if (skip && value >= skip->dwColorSpaceLowValue && value <= skip->dwColorSpaceHighValue)
            continue;
        unsigned r, g, b, alpha;
        if (format.dwRGBAlphaBitMask == 0x8000) {
            alpha = (value & 0x8000) ? 255 : 0;
            r = expand5((value >> 10) & 31);
            g = expand5((value >> 5) & 31);
            b = expand5(value & 31);
        } else if (format.dwRGBAlphaBitMask == 0xf000) {
            alpha = (value >> 12) * 17;
            r = ((value >> 8) & 15) * 17;
            g = ((value >> 4) & 15) * 17;
            b = (value & 15) * 17;
        } else {
            alpha = value >> 24;
            r = (value >> 16) & 255;
            g = (value >> 8) & 255;
            b = value & 255;
        }
        const auto color = sizeof(Pixel) == 2 ? ((r & 248) << 8) | ((g & 252) << 3) | (b >> 3)
                                              : (r << 16) | (g << 8) | b;
        const auto weight = !(layer.flags & DDOVER_ALPHASRC) ? layer.weight
                            : layer.flags & DDOVER_ALPHASRCNEG ? 255 - alpha : alpha;
        out[x] = composite(Pixel(color), out[x], weight);
    }
}
} // namespace rse7
