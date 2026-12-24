/**
 * Фабрики DirectDraw и переход через QueryInterface к Direct3D 1–7.
 * Виртуальные режимы задают размер поверхности в VMM. Рабочий стол хоста
 * и системный DDRAW.DLL гостя при этом остаются без изменений.
 */
#include <initguid.h>
#include "yuv_overlay.hpp"

namespace rse7 {
HRESULT Draw::query(REFIID id, void **out) {
    if (id == unknown || id == IID_IDirectDraw)
        return expose(dd, this, out);
    if (id == IID_IDirectDraw2)
        return expose(dd2, this, out);
    if (id == IID_IDirectDraw4)
        return expose(dd4, this, out);
    if (id == IID_IDirectDraw7)
        return expose(dd7, this, out);
    if (id == IID_IDirect3D)
        return expose(api, this, out);
    if (id == IID_IDirect3D2)
        return expose(api2, this, out);
    if (id == IID_IDirect3D3)
        return expose(api3, this, out);
    if (id == IID_IDirect3D7)
        return expose(api7, this, out);
    return E_NOINTERFACE;
}
void Draw::close() { releaseLegacy(); }

namespace {
void desktop(Draw *d) {
    d->width = GetSystemMetrics(SM_CXSCREEN);
    d->height = GetSystemMetrics(SM_CYSCREEN);
    d->bits = 32;
}
HRESULT mode(Draw *d, DWORD w, DWORD h, DWORD bits) {
    if (d->primary)
        return DDERR_SURFACEBUSY;
    if (w < 64 || h < 64 || w > screenExtent || h > 1536 || (bits != 8 && bits != 16 && bits != 32))
        return DDERR_INVALIDMODE;
    d->width = w;
    d->height = h;
    d->bits = bits;
    return DD_OK;
}
template <class Desc> void describe(Desc &desc, DWORD w, DWORD h, DWORD bits) {
    __stosb(reinterpret_cast<BYTE *>(&desc), 0, sizeof(desc));
    desc.dwSize = sizeof(desc);
    desc.dwFlags = DDSD_WIDTH | DDSD_HEIGHT | DDSD_PITCH | DDSD_PIXELFORMAT | DDSD_REFRESHRATE;
    desc.dwWidth = w;
    desc.dwHeight = h;
    desc.lPitch = ((w * (bits / 8) + 3) & ~3u);
    desc.dwRefreshRate = 60;
    desc.ddpfPixelFormat = rgb(bits);
}
HRESULT capabilities(DDCAPS *c, bool hardware, Draw *draw) {
    if (!c)
        return DD_OK;
    const auto n = c->dwSize;
    if (n < sizeof(DDCAPS_DX3) || n > sizeof(*c))
        return DDERR_INVALIDPARAMS;
    DDCAPS result;
    __stosb(reinterpret_cast<BYTE *>(&result), 0, sizeof(result));
    result.dwSize = n;
    if (hardware) {
        result.dwPalCaps = DDPCAPS_8BIT | DDPCAPS_ALLOW256 | DDPCAPS_PRIMARYSURFACE;
        result.dwCaps = DDCAPS_PALETTE | DDCAPS_3D | DDCAPS_BLT | DDCAPS_BLTCOLORFILL | DDCAPS_COLORKEY |
                        DDCAPS_BLTSTRETCH | DDCAPS_OVERLAY | DDCAPS_OVERLAYSTRETCH;
        if (draw->bits != 8) {
            result.dwCaps |= DDCAPS_OVERLAYFOURCC | DDCAPS_ALPHA;
            result.dwFXCaps |= DDFXCAPS_OVERLAYALPHA;
            result.dwFXAlphaCaps = DDFXALPHACAPS_OVERLAYALPHAPIXELS | DDFXALPHACAPS_OVERLAYALPHAPIXELSNEG;
            result.dwAlphaOverlayPixelBitDepths = DDBD_1 | DDBD_4 | DDBD_8;
            result.dwAlphaOverlayConstBitDepths = DDBD_2 | DDBD_4 | DDBD_8;
            result.dwNumFourCCCodes = _countof(yuv::codes);
        }
        result.dwMaxVisibleOverlays = 1;
        result.dwCurrVisibleOverlays = draw->overlay.source ? 1 : 0;
        result.dwMinOverlayStretch = 1;
        result.dwMaxOverlayStretch = 2048000;
        result.dwCKeyCaps =
            DDCKEYCAPS_SRCOVERLAY | DDCKEYCAPS_DESTOVERLAY | DDCKEYCAPS_SRCOVERLAYCLRSPACE |
            DDCKEYCAPS_DESTOVERLAYCLRSPACE | DDCKEYCAPS_SRCBLT | DDCKEYCAPS_DESTBLT | DDCKEYCAPS_SRCBLTCLRSPACE | DDCKEYCAPS_DESTBLTCLRSPACE;
        result.dwVidMemTotal = videoBytes;
        result.dwVidMemFree = availableVideoBytes();
        result.ddsOldCaps.dwCaps = DDSCAPS_PRIMARYSURFACE | DDSCAPS_BACKBUFFER | DDSCAPS_3DDEVICE |
                                   DDSCAPS_OVERLAY | DDSCAPS_FLIP | DDSCAPS_TEXTURE | DDSCAPS_ZBUFFER | DDSCAPS_OFFSCREENPLAIN;
        result.ddsCaps.dwCaps = result.ddsOldCaps.dwCaps;
        result.dwZBufferBitDepths = DDBD_16 | DDBD_24 | DDBD_32;
    }
    __movsb(reinterpret_cast<BYTE *>(c), reinterpret_cast<BYTE *>(&result), n);
    return DD_OK;
}
template <class T, class Desc, class S, class Callback> void connect(REFIID sid) {
    auto &v = init<T, Draw>();
    v.CreateClipper = [](T *, DWORD flags, IDirectDrawClipper **out, IUnknown *outer) {
        return makeClipper(flags, out, outer);
    };
    v.CreatePalette = [](T *p, DWORD caps, PALETTEENTRY *entries, IDirectDrawPalette **out, IUnknown *outer) {
        return makePalette(owner<Draw>(p), caps, entries, out, outer);
    };
    v.SetCooperativeLevel = [](T *p, HWND w, DWORD flags) {
        if ((flags & DDSCL_EXCLUSIVE) && !w)
            return DDERR_INVALIDPARAMS;
        owner<Draw>(p)->window = w;
#ifdef RSE_WIN32_LAYER
        nativeWindow(w);
#endif
        return DD_OK;
    };
    if constexpr (std::is_same_v<T, IDirectDraw>)
        v.SetDisplayMode = [](T *p, DWORD w, DWORD h, DWORD bits) {
            return mode(owner<Draw>(p), w, h, bits);
        };
    else {
        v.SetDisplayMode = [](T *p, DWORD w, DWORD h, DWORD bits, DWORD, DWORD) {
            return mode(owner<Draw>(p), w, h, bits);
        };
        using Caps = std::conditional_t<std::is_same_v<T, IDirectDraw2>, DDSCAPS, DDSCAPS2>;
        v.GetAvailableVidMem = [](T *, Caps *, DWORD *total, DWORD *free) {
            if (!total && !free)
                return DDERR_INVALIDPARAMS;
            if (total)
                *total = videoBytes;
            if (free)
                *free = availableVideoBytes();
            return DD_OK;
        };
    }
    v.RestoreDisplayMode = [](T *p) {
        desktop(owner<Draw>(p));
        return DD_OK;
    };
    v.GetDisplayMode = [](T *p, Desc *out) {
        if (!out || out->dwSize != sizeof(Desc))
            return DDERR_INVALIDPARAMS;
        auto *d = owner<Draw>(p);
        describe(*out, d->width, d->height, d->bits);
        return DD_OK;
    };
    v.GetCaps = [](T *p, DDCAPS *hw, DDCAPS *sw) {
        if (!hw && !sw)
            return DDERR_INVALIDPARAMS;
        auto hr = capabilities(hw, true, owner<Draw>(p));
        return FAILED(hr) ? hr : capabilities(sw, false, owner<Draw>(p));
    };
    v.GetFourCCCodes = [](T *p, DWORD *count, DWORD *codes) {
        return yuv::enumerate(owner<Draw>(p)->bits, count, codes);
    };
    v.GetMonitorFrequency = [](T *, DWORD *rate) {
        if (!rate)
            return DDERR_INVALIDPARAMS;
        *rate = 60;
        return DD_OK;
    };
    v.EnumDisplayModes = [](T *, DWORD, Desc *filter, void *ctx, Callback cb) {
        if (!cb || (filter && filter->dwSize != sizeof(Desc)))
            return DDERR_INVALIDPARAMS;
        unsigned modes[][2] = {{640, 480},  {800, 600},   {1024, 768},  {1280, 720},
                                         {1280, 960}, {1280, 1024}, {1600, 1200}, {1920, 1080}
#ifdef RSE_WIN32_LAYER
                                         ,{0,0}
#endif
        };
#ifdef RSE_WIN32_LAYER
        // Меню пересохраняет только перечисленные DirectDraw размеры.
        auto& requested=modes[sizeof(modes)/sizeof(modes[0])-1];
        nativeDisplayMode(requested[0],requested[1]);
        for(auto& m:modes) {
            if(&m==&requested)break;
            if(m[0]==requested[0] && m[1]==requested[1])requested[0]=0;
        }
#endif
        for (auto &m : modes)
            for (unsigned b = 8; b <= 32; b *= 2) {
                if (!m[0])break;
                if (filter &&
                    (((filter->dwFlags & DDSD_WIDTH) && filter->dwWidth != m[0]) ||
                     ((filter->dwFlags & DDSD_HEIGHT) && filter->dwHeight != m[1]) ||
                     ((filter->dwFlags & DDSD_PIXELFORMAT) && filter->ddpfPixelFormat.dwRGBBitCount != b)))
                    continue;
                Desc item;
                describe(item, m[0], m[1], b);
                if (cb(&item, ctx) == DDENUMRET_CANCEL)
                    return DD_OK;
            }
        return DD_OK;
    };
    static const GUID *surfaceId = &sid;
    v.CreateSurface = [](T *p, Desc *desc, S **out, IUnknown *outer) {
        if (!out || !desc || desc->dwSize != sizeof(Desc) || outer)
            return DDERR_INVALIDPARAMS;
        *out = nullptr;
        auto *d = owner<Draw>(p);
        DWORD caps = desc->ddsCaps.dwCaps;
        if constexpr (std::is_same_v<Desc, DDSURFACEDESC2>) {
            if ((caps & DDSCAPS_TEXTURE) &&
                (desc->ddsCaps.dwCaps2 & (DDSCAPS2_TEXTUREMANAGE | DDSCAPS2_D3DTEXTUREMANAGE)))
                caps = (caps & ~(DDSCAPS_VIDEOMEMORY | DDSCAPS_LOCALVIDMEM)) | DDSCAPS_SYSTEMMEMORY;
        }
        const bool primary = (caps & DDSCAPS_PRIMARYSURFACE) != 0;
        if (primary && d->primary)
            return DDERR_PRIMARYSURFACEALREADYEXISTS;
        const auto count = (desc->dwFlags & DDSD_BACKBUFFERCOUNT) ? desc->dwBackBufferCount : 0;
        const bool overlay = (caps & DDSCAPS_OVERLAY) != 0;
        if (overlay && (caps & (DDSCAPS_PRIMARYSURFACE | DDSCAPS_TEXTURE | DDSCAPS_ZBUFFER |
                               DDSCAPS_3DDEVICE | DDSCAPS_BACKBUFFER | DDSCAPS_OFFSCREENPLAIN)))
            return DDERR_INVALIDCAPS;
        if (count > 1 || (count && !primary && !overlay))
            return DDERR_UNSUPPORTED;
        auto fmt = (desc->dwFlags & DDSD_PIXELFORMAT) ? desc->ddpfPixelFormat : rgb(d->bits);
        if (overlay && !(fmt.dwFlags & DDPF_FOURCC) && fmt.dwRGBBitCount != d->bits &&
            (d->bits == 8 || !(fmt.dwFlags & DDPF_ALPHAPIXELS) || fmt.dwRGBBitCount == 8))
            return DDERR_INVALIDPIXELFORMAT;
        Surface *s = nullptr;
        HRESULT hr = makeSurface(d, primary ? d->width : desc->dwWidth, primary ? d->height : desc->dwHeight,
                                 caps, fmt, &s);
        if (FAILED(hr)) {
            // Отказ CreateSurface часто проявляется позже, уже в коде игры.
            char message[160];
            wsprintfA(message, "RSE CreateSurface %08lx %lux%lu bpp=%lu caps=%08lx free=%lu\n",
                      DWORD(hr), desc->dwWidth, desc->dwHeight, fmt.dwRGBBitCount, caps, availableVideoBytes());
            for (auto *ch = message; *ch; ++ch)
                __outbyte(0xe9, *ch);
            return hr;
        }
        if (desc->dwFlags & DDSD_CKSRCBLT)
            hr = s->setKey(DDCKEY_SRCBLT | DDCKEY_COLORSPACE, &desc->ddckCKSrcBlt);
        if (SUCCEEDED(hr) && (desc->dwFlags & DDSD_CKDESTBLT))
            hr = s->setKey(DDCKEY_DESTBLT | DDCKEY_COLORSPACE, &desc->ddckCKDestBlt);
        if (SUCCEEDED(hr) && (desc->dwFlags & DDSD_CKSRCOVERLAY))
            hr = s->setKey(DDCKEY_SRCOVERLAY | DDCKEY_COLORSPACE, &desc->ddckCKSrcOverlay);
        if (SUCCEEDED(hr) && (desc->dwFlags & DDSD_CKDESTOVERLAY))
            hr = s->setKey(DDCKEY_DESTOVERLAY | DDCKEY_COLORSPACE, &desc->ddckCKDestOverlay);
        if (SUCCEEDED(hr) && count) {
            s->caps |= DDSCAPS_FRONTBUFFER;
            hr = makeSurface(d, s->width, s->height, (caps & ~DDSCAPS_PRIMARYSURFACE) | DDSCAPS_BACKBUFFER,
                             fmt, &s->back);
        }
        if (SUCCEEDED(hr))
            hr = s->query(*surfaceId, reinterpret_cast<void **>(out));
        drop(s);
        return hr;
    };
}
void initializeAll() {
    connect<IDirectDraw, DDSURFACEDESC, IDirectDrawSurface, LPDDENUMMODESCALLBACK>(IID_IDirectDrawSurface);
    connect<IDirectDraw2, DDSURFACEDESC, IDirectDrawSurface, LPDDENUMMODESCALLBACK>(IID_IDirectDrawSurface);
    connect<IDirectDraw4, DDSURFACEDESC2, IDirectDrawSurface4, LPDDENUMMODESCALLBACK2>(
        IID_IDirectDrawSurface4);
    connect<IDirectDraw7, DDSURFACEDESC2, IDirectDrawSurface7, LPDDENUMMODESCALLBACK2>(
        IID_IDirectDrawSurface7);
    initSurfaces();
    initFactories();
    initDevices();
    initGeometry();
    initViews();
    initMaterials();
    initLights();
    initExecute();
}
} // namespace
} // namespace rse7

/// Создаёт клиент только при доступности очереди RSE, без агрегации COM.
extern "C" HRESULT WINAPI DirectDrawCreateEx(GUID *guid, void **out, REFIID id, IUnknown *outer) {
    using namespace rse7;
    if (!out || outer)
        return DDERR_INVALIDPARAMS;
    *out = nullptr;
    if (guid && reinterpret_cast<ULONG_PTR>(guid) != DDCREATE_HARDWAREONLY)
        return DDERR_INVALIDDIRECTDRAWGUID;
    if (!acquireLegacy())
        return DDERR_NODIRECTDRAWHW;
    static bool ready;
    if (!ready) {
        initializeAll();
        ready = true;
    }
    auto *d = allocate<Draw>();
    if (!d) {
        releaseLegacy();
        return E_OUTOFMEMORY;
    }
    d->refs = 1;
    desktop(d);
    auto hr = d->query(id, out);
    drop(d);
    return hr;
}
/// Возвращает базовую версию DirectDraw для старых приложений.
extern "C" HRESULT WINAPI DirectDrawCreate(GUID *guid, IDirectDraw **out, IUnknown *outer) {
    return DirectDrawCreateEx(guid, reinterpret_cast<void **>(out), IID_IDirectDraw, outer);
}
/// Перечисляет основной виртуальный адаптер.
extern "C" HRESULT WINAPI DirectDrawEnumerateA(LPDDENUMCALLBACKA cb, void *ctx) {
    if (!cb)
        return DDERR_INVALIDPARAMS;
    char name[] = "RSE Graphics", driver[] = "RSE.DRV";
    cb(nullptr, name, driver, ctx);
    return DD_OK;
}
