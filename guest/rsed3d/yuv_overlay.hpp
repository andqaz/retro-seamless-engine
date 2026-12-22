/**
 * Упакованные видеоформаты DirectDraw 4:2:2. Декодирует пары YUY2 и UYVY
 * в RGB565 либо XRGB8888 во время сборки выходной полосы. Цветовые ключи
 * назначения сравниваются с исходным пикселем до преобразования.
 */
#pragma once
#include "overlay_alpha.hpp"

namespace rse7::yuv {
constexpr DWORD yuy2 = MAKEFOURCC('Y', 'U', 'Y', '2');
constexpr DWORD uyvy = MAKEFOURCC('U', 'Y', 'V', 'Y');
constexpr DWORD codes[] = {yuy2, uyvy};

/// Перечисляет форматы для режимов с прямым цветом в пределах ёмкости вызывающего кода.
inline HRESULT enumerate(DWORD bits, DWORD *count, DWORD *dest) {
    if (!count)
        return DDERR_INVALIDPARAMS;
    const DWORD available = bits == 8 ? 0 : _countof(codes);
    if (!dest) {
        *count = available;
        return DD_OK;
    }
    *count = min(*count, available);
    for (DWORD i = 0; i < *count; ++i)
        dest[i] = codes[i];
    return DD_OK;
}

namespace {
unsigned channel(int fixed) {
    const int value = (fixed + 128) >> 8;
    return value < 0 ? 0 : value > 255 ? 255 : unsigned(value);
}
} // namespace

/// Масштабирует строку с произвольным началом кадрирования. Соседние пиксели делят U и V.
template <class Pixel>
void drawRow(BYTE *dst, const BYTE *src, const RECT &crop, unsigned width, DWORD code,
             const DDCOLORKEY *accept, unsigned offset, unsigned scaleWidth, unsigned weight) {
    auto *out = reinterpret_cast<Pixel *>(dst);
    const unsigned luma = code == yuy2 ? 0 : 1;
    for (unsigned x = 0; x < width; ++x) {
        if (accept && (out[x] < accept->dwColorSpaceLowValue || out[x] > accept->dwColorSpaceHighValue))
            continue;
        const unsigned index = crop.left + (x + offset) * (crop.right - crop.left) / scaleWidth;
        const auto *pair = src + (index / 2) * 4;
        // BT.601 с телевизионным диапазоном яркости 16..235, коэффициенты в формате 8.8.
        const int y = 298 * (pair[luma + (index & 1) * 2] - 16);
        const int u = pair[1 - luma] - 128, v = pair[3 - luma] - 128;
        const auto r = channel(y + 409 * v), g = channel(y - 100 * u - 208 * v), b = channel(y + 516 * u);
        const auto color = sizeof(Pixel) == 2 ? ((r & 248) << 8) | ((g & 252) << 3) | (b >> 3)
                                              : (r << 16) | (g << 8) | b;
        out[x] = composite(Pixel(color), out[x], weight);
    }
}
} // namespace rse7::yuv
