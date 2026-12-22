/**
 * Палитра DirectDraw и вывод поверхностей без устройства Direct3D.
 * Изменение записей передаёт в VMM только таблицу цветов. При Flip
 * сохраняется идентичность объектов COM, меняется память их страниц.
 */
#include "legacy7.hpp"
namespace rse7 {
namespace {
Surface *screen;
HRESULT publish(Palette *pal) {
    unsigned rgb[256];
    for (unsigned i = 0; i < 256; ++i) {
        const auto c = pal ? pal->colors[i] : PALETTEENTRY{BYTE(i), BYTE(i), BYTE(i), 0};
        rgb[i] = (unsigned(c.peRed) << 16) | (unsigned(c.peGreen) << 8) | c.peBlue;
    }
    const unsigned cmd = RD_2D_PALETTE;
    return submit(&cmd, 1, rgb, sizeof(rgb));
}
HRESULT display(Surface *primary, Surface *src) {
    if (active || (screen && screen != primary))
        return DDERR_SURFACEBUSY;
    const auto &overlay = primary->draw->overlay;
    if (overlay.source && overlay.source->locked)
        return DDERR_SURFACEBUSY;
    if (src->format.dwRGBBitCount == 8 && screen != primary) {
        auto hr = publish(primary->palette);
        if (FAILED(hr))
            return hr;
    }
    const RGNDATA *clips = nullptr;
    if (overlay.source) {
        const auto hr = clipList(primary, &clips);
        if (FAILED(hr)) return hr;
    }
    if (primary->draw->window)
        presentSystemCursor(primary->draw->window, true);
    const unsigned limit = (RGL_WORDS - 12) * 4 / src->pitch;
    for (unsigned y = 0; y < src->height; y += limit) {
        const unsigned count = src->height - y < limit ? src->height - y : limit;
        const unsigned args[]{RD_2D_ROWS, src->width, src->height, src->format.dwRGBBitCount, y, count};
        auto *rows = src->data + y * src->pitch;
        const unsigned bytes = count * src->pitch;
        if (overlay.source && LONG(y) < overlay.to.bottom && LONG(y + count) > overlay.to.top) {
            auto *packet = scanoutRows(bytes);
            if (!packet)
                return DDERR_INVALIDPARAMS;
            __movsb(packet, rows, bytes);
            RECT strip{0, LONG(y), LONG(src->width), LONG(y + count)};
            if (!clips) {
                composeOverlay(overlay, primary, packet, y, strip);
            } else {
                const auto *regions = reinterpret_cast<const RECT *>(clips->Buffer);
                RECT part{};
                for (DWORD i = 0; i < clips->rdh.nCount; ++i)
                    if (IntersectRect(&part, &strip, regions + i))
                        composeOverlay(overlay, primary, packet, y, part);
            }
            rows = packet;
        }
        auto hr = submit(args, 6, rows, bytes);
        if (FAILED(hr))
            return hr;
    }
    screen = primary;
    return DD_OK;
}
HRESULT entries(Palette *pal, DWORD flags, DWORD first, DWORD count, PALETTEENTRY *values, bool write) {
    if (flags || !values || first >= 256 || !count || count > 256 - first)
        return DDERR_INVALIDPARAMS;
    auto *dst = reinterpret_cast<BYTE *>(pal->colors + first);
    auto *src = reinterpret_cast<BYTE *>(values);
    if (!write) {
        __movsb(src, dst, count * sizeof(*values));
        return DD_OK;
    }
    if (screen && screen->palette == pal && screen->locked)
        return DDERR_SURFACEBUSY;
    __movsb(dst, src, count * sizeof(*values));
    if (!(pal->caps & DDPCAPS_ALLOW256)) {
        pal->colors[0] = {0, 0, 0, 0};
        pal->colors[255] = {255, 255, 255, 0};
    }
    return screen && screen->palette == pal ? publish(pal) : DD_OK;
}
void initPalette() {
    auto &v = init<IDirectDrawPalette, Palette>();
    v.GetCaps = [](IDirectDrawPalette *p, DWORD *caps) {
        if (!caps)
            return DDERR_INVALIDPARAMS;
        auto *pal = owner<Palette>(p);
        *caps = pal->caps;
        if (pal->draw->primary && pal->draw->primary->palette == pal)
            *caps |= DDPCAPS_PRIMARYSURFACE;
        return DD_OK;
    };
    v.GetEntries = [](IDirectDrawPalette *p, DWORD f, DWORD i, DWORD n, PALETTEENTRY *data) {
        return entries(owner<Palette>(p), f, i, n, data, false);
    };
    v.SetEntries = [](IDirectDrawPalette *p, DWORD f, DWORD i, DWORD n, PALETTEENTRY *data) {
        return entries(owner<Palette>(p), f, i, n, data, true);
    };
    v.Initialize = [](IDirectDrawPalette *, IDirectDraw *, DWORD, PALETTEENTRY *) {
        return DDERR_ALREADYINITIALIZED;
    };
}
} // namespace
HRESULT Palette::query(REFIID id, void **out) {
    return id == unknown || id == IID_IDirectDrawPalette ? expose(client, this, out) : E_NOINTERFACE;
}
void Palette::close() { drop(draw); }
HRESULT makePalette(Draw *d, DWORD caps, PALETTEENTRY *data, IDirectDrawPalette **out, IUnknown *outer) {
    if (!out || outer)
        return DDERR_INVALIDPARAMS;
    *out = nullptr;
    if (!(caps & DDPCAPS_8BIT) ||
        (caps & ~(DDPCAPS_8BIT | DDPCAPS_ALLOW256 | DDPCAPS_INITIALIZE | DDPCAPS_ALPHA)))
        return DDERR_UNSUPPORTED;
    if (!table<IDirectDrawPalette>.GetEntries)
        initPalette();
    auto *pal = allocate<Palette>();
    if (!pal)
        return E_OUTOFMEMORY;
    pal->draw = d;
    ++d->refs;
    pal->refs = 1;
    pal->caps = caps;
    if (data)
        entries(pal, 0, 0, 256, data, true);
    *out = face(pal->client, pal);
    return DD_OK;
}
Palette *effectivePalette(Surface *s) {
    auto *front = s->draw->primary;
    return !s->palette && front && front->back == s ? front->palette : s->palette;
}
HRESULT attachPalette(Surface *s, IDirectDrawPalette *obj) {
    if (s->format.dwRGBBitCount != 8)
        return DDERR_INVALIDPIXELFORMAT;
    if (s->locked)
        return DDERR_SURFACEBUSY;
    if (obj && obj->lpVtbl != &table<IDirectDrawPalette>)
        return DDERR_INVALIDOBJECT;
    auto *pal = obj ? owner<Palette>(obj) : nullptr;
    if (pal && pal->draw != s->draw)
        return DDERR_INVALIDOBJECT;
    if (screen == s) {
        auto hr = publish(pal);
        if (FAILED(hr))
            return hr;
    }
    if (pal)
        ++pal->refs;
    drop(s->palette);
    s->palette = pal;
    return DD_OK;
}
HRESULT changed(Surface *s) {
    s->dirty = true;
    if (active && active->target == s)
        return transfer(s, false);
    if (s == s->draw->overlay.source) {
        auto *front = s->draw->primary;
        return front->locked ? DDERR_SURFACEBUSY : display(front, front);
    }
    return s == s->draw->primary && !active ? display(s, s) : DD_OK;
}
HRESULT flip(Surface *s) {
    auto *back = s->back;
    if (s->locked || back->locked)
        return DDERR_SURFACEBUSY;
    if (s->caps & DDSCAPS_OVERLAY) {
        std::swap(s->data, back->data);
        auto hr = changed(s);
        if (FAILED(hr))
            std::swap(s->data, back->data);
        return hr;
    }
    if (active)
        return present(back);
    auto hr = display(s, back);
    if (SUCCEEDED(hr)) {
        auto *pixels = s->data;
        s->data = back->data;
        back->data = pixels;
        s->dirty = back->dirty = true;
    }
    return hr;
}
void closeScreen(Surface *s) {
    if (s && screen == s) {
        send(RD_2D_CLOSE);
        screen = nullptr;
    }
}
} // namespace rse7