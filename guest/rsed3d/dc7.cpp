/**
 * Доступ GDI к поверхности DirectDraw через временную DIB с верхней
 * первой строкой. На время действия HDC поверхность недоступна для
 * Lock и Flip. Удаление поверхности также освобождает объекты GDI.
 */
#include "legacy7.hpp"
namespace rse7 {
namespace {
struct DibInfo {
    BITMAPINFOHEADER header;
    union {
        DWORD masks[3];
        RGBQUAD colors[256];
    };
};
void dispose(Surface *s) {
    if (s->previous)
        SelectObject(s->dc, s->previous);
    if (s->bitmap)
        DeleteObject(s->bitmap);
    if (s->dc)
        DeleteDC(s->dc);
    s->previous = nullptr;
    s->bitmap = nullptr;
    s->dc = nullptr;
    s->dib = nullptr;
}
} // namespace
HRESULT acquireDC(Surface *s, HDC *out) {
    if (!out)
        return DDERR_INVALIDPARAMS;
    *out = nullptr;
    if (s->dc)
        return DDERR_DCALREADYCREATED;
    if (s->locked)
        return DDERR_SURFACEBUSY;
    if ((s->caps & DDSCAPS_ZBUFFER) || (s->format.dwFlags & DDPF_FOURCC))
        return DDERR_INVALIDPIXELFORMAT;
    if (active && active->target == s && !s->dirty) {
        auto hr = transfer(s, true);
        if (FAILED(hr))
            return hr;
    }
    DibInfo info;
    __stosb(reinterpret_cast<BYTE *>(&info), 0, sizeof(info));
    auto &h = info.header;
    h.biSize = sizeof(h);
    h.biWidth = LONG(s->width);
    h.biHeight = -LONG(s->height);
    h.biPlanes = 1;
    h.biBitCount = WORD(s->format.dwRGBBitCount);
    if (h.biBitCount == 16) {
        h.biCompression = BI_BITFIELDS;
        info.masks[0] = s->format.dwRBitMask;
        info.masks[1] = s->format.dwGBitMask;
        info.masks[2] = s->format.dwBBitMask;
    } else if (h.biBitCount == 8) {
        auto *pal = effectivePalette(s);
        h.biClrUsed = 256;
        for (unsigned i = 0; i < 256; ++i) {
            auto c = pal ? pal->colors[i] : PALETTEENTRY{BYTE(i), BYTE(i), BYTE(i), 0};
            info.colors[i] = {c.peBlue, c.peGreen, c.peRed, 0};
        }
    }
    s->dc = CreateCompatibleDC(nullptr);
    if (!s->dc)
        return DDERR_CANTCREATEDC;
    s->bitmap =
        CreateDIBSection(s->dc, reinterpret_cast<BITMAPINFO *>(&info), DIB_RGB_COLORS, &s->dib, nullptr, 0);
    if (!s->bitmap || !s->dib || !(s->previous = SelectObject(s->dc, s->bitmap))) {
        dispose(s);
        return DDERR_CANTCREATEDC;
    }
    __movsb(static_cast<BYTE *>(s->dib), s->data, s->pitch * s->height);
    s->locked = true;
    *out = s->dc;
    return DD_OK;
}
HRESULT releaseDC(Surface *s, HDC dc, bool save) {
    if (!dc || s->dc != dc)
        return DDERR_INVALIDPARAMS;
    // Завершаем пакет GDI до доступа процессора к памяти DIB.
    if (save) {
        GdiFlush();
        __movsb(s->data, static_cast<BYTE *>(s->dib), s->pitch * s->height);
    }
    dispose(s);
    s->locked = false;
    return save ? changed(s) : DD_OK;
}
} // namespace rse7