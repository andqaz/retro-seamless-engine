/**
 * Общее аппаратное устройство Direct3D 1–7. Управляет жизненным циклом
 * сцены, преобразованиями, привязкой текстур и переводом старых состояний
 * в проверяемые команды RSE для аппаратного HAL.
 */
#include "legacy7.hpp"
namespace rse7 {
Device *active;
HRESULT Device::query(REFIID id, void **out) {
    if (id == unknown || id == IID_IDirect3DDevice)
        return expose(dev, this, out);
    if (id == IID_IDirect3DDevice2)
        return expose(dev2, this, out);
    if (id == IID_IDirect3DDevice3)
        return expose(dev3, this, out);
    if (id == IID_IDirect3DDevice7)
        return expose(dev7, this, out);
    return E_NOINTERFACE;
}
void Device::close() {
    if (scene)
        send(RD_END);
    if (batch)
        VirtualFree(batch, 0, MEM_RELEASE);
    view = nullptr;
    while (views) {
        auto *item = views;
        views = item->next;
        item->device = nullptr;
        item->next = nullptr;
        drop(item);
    }
    for (auto *m : matrices)
        if (m)
            HeapFree(GetProcessHeap(), 0, m);
    for (auto *t : textures)
        drop(t);
    closeBlocks();
    send(RD_CLOSE);
    for (auto *s : surfaces)
        if (s)
            s->resident = false;
    drop(target);
    active = nullptr;
}
HRESULT openDevice(Surface *s, REFIID id, void **out) {
    if (s->format.dwRGBBitCount == 8)
        return DDERR_INVALIDPIXELFORMAT;
    if (!out || !(s->caps & DDSCAPS_3DDEVICE) || s->locked)
        return DDERR_INVALIDPARAMS;
    if (active)
        return active->target == s ? active->query(id, out) : DDERR_SURFACEBUSY;
    auto *d = allocate<Device>();
    if (!d)
        return E_OUTOFMEMORY;
    s->draw->overlay.source = nullptr;
    closeScreen(s->draw->primary);
    auto hr = send(RD_OPEN, s->width, s->height);
    if (FAILED(hr)) {
        HeapFree(GetProcessHeap(), 0, d);
        return hr;
    }
    d->refs = 1;
    d->target = s;
    ++s->refs;
    active = d;
    // До версии 7 обычно передают уже освещённые TL-вершины.
    if (id != IID_IDirect3DDevice7)
        hr = send(RD_RENDER, D3DRENDERSTATE_LIGHTING, FALSE);
    if (SUCCEEDED(hr))
        hr = d->query(id, out);
    drop(d);
    return hr;
}
HRESULT setArea(Device *d, const D3DVIEWPORT7 *area) {
    if (!area || !area->dwWidth || !area->dwHeight || area->dwWidth > d->target->width ||
        area->dwHeight > d->target->height || area->dwX > d->target->width - area->dwWidth ||
        area->dwY > d->target->height - area->dwHeight)
        return DDERR_INVALIDPARAMS;
    const unsigned op = RD_VIEWPORT;
    return submit(&op, 1, area, sizeof(*area));
}
unsigned matrixKey(DWORD key) {
    if (key == D3DTRANSFORMSTATE_WORLD)
        return 256;
    if (key >= D3DTRANSFORMSTATE_WORLD1 && key <= D3DTRANSFORMSTATE_WORLD3)
        return 257 + key - D3DTRANSFORMSTATE_WORLD1;
    return key;
}
HRESULT clear(DWORD flags, DWORD color, float z, DWORD stencil, DWORD count, const D3DRECT *rects) {
    union {
        float f;
        unsigned bits;
    } depth{z};
    if (count > 4096 || (count && !rects))
        return DDERR_INVALIDPARAMS;
    const unsigned args[]{RD_CLEAR, flags, color, depth.bits, stencil};
    return submit(args, 5, rects, count * sizeof(D3DRECT));
}
HRESULT renderState(Device *d, DWORD key, DWORD value) {
    switch (key) {
    case D3DRENDERSTATE_TEXTUREHANDLE:
        if (value >= _countof(surfaces) || (value && !surfaces[value]))
            return DDERR_INVALIDPARAMS;
        return bind(d, 0, surfaces[value]);
    case D3DRENDERSTATE_TEXTUREADDRESS: {
        auto hr = send(RD_SAMPLER, 0, 1, value);
        return FAILED(hr) ? hr : send(RD_SAMPLER, 0, 2, value);
    }
    case D3DRENDERSTATE_TEXTUREADDRESSU:
        return send(RD_SAMPLER, 0, 1, value);
    case D3DRENDERSTATE_TEXTUREADDRESSV:
        return send(RD_SAMPLER, 0, 2, value);
    case D3DRENDERSTATE_TEXTUREMAG:
        return send(RD_SAMPLER, 0, 5, value);
    case D3DRENDERSTATE_TEXTUREMIN:
        return send(RD_SAMPLER, 0, 6, value);
    case D3DRENDERSTATE_TEXTUREMAPBLEND:
        if (value != D3DTBLEND_COPY && value != D3DTBLEND_MODULATE && value != D3DTBLEND_MODULATEALPHA)
            return DDERR_UNSUPPORTED;
        return send(RD_STAGE, 0, D3DTSS_COLOROP,
                    value == D3DTBLEND_COPY ? D3DTOP_SELECTARG1 : D3DTOP_MODULATE);
    default:
        return send(RD_RENDER, key, value);
    }
}
namespace {
template <class T, class Parent> void common(REFIID factoryId) {
    auto &v = init<T, Device>();
    static auto *iid = &factoryId;
    v.GetDirect3D = [](T *p, Parent **out) {
        if (!out)
            return DDERR_INVALIDPARAMS;
        return owner<Device>(p)->target->draw->query(*iid, reinterpret_cast<void **>(out));
    };
    v.BeginScene = [](T *p) {
        auto *d = owner<Device>(p);
        if (d->scene || d->target->locked)
            return DDERR_SURFACEBUSY;
        if (d->target->dirty) {
            auto hr = transfer(d->target, false);
            if (FAILED(hr))
                return hr;
        }
        for (unsigned i = 0; i < 8; ++i)
            if (d->textures[i] && d->textures[i]->dirty) {
                auto hr = bind(d, i, d->textures[i]);
                if (FAILED(hr))
                    return hr;
            }
        auto hr = send(RD_BEGIN);
        if (SUCCEEDED(hr))
            d->scene = true;
        return hr;
    };
    v.EndScene = [](T *p) {
        auto *d = owner<Device>(p);
        if (!d->scene)
            return DDERR_INVALIDPARAMS;
        auto hr = send(RD_END);
        if (FAILED(hr))
            return hr;
        d->scene = false;
        return d->target == d->target->draw->primary ? present(d->target) : DD_OK;
    };
    if constexpr (std::is_same_v<T, IDirect3DDevice7>)
        v.GetCaps = [](T *, D3DDEVICEDESC7 *c) { return capabilities(c); };
    else
        v.GetCaps = [](T *, D3DDEVICEDESC *hw, D3DDEVICEDESC *sw) { return capabilities(hw, sw); };
    if constexpr (std::is_same_v<T, IDirect3DDevice> || std::is_same_v<T, IDirect3DDevice2>) {
        v.EnumTextureFormats = [](T *, LPD3DENUMTEXTUREFORMATSCALLBACK cb, void *ctx) {
            if (!cb)
                return DDERR_INVALIDPARAMS;
            DDSURFACEDESC desc;
            __stosb(reinterpret_cast<BYTE *>(&desc), 0, sizeof(desc));
            desc.dwSize = sizeof(desc);
            desc.dwFlags = DDSD_PIXELFORMAT | DDSD_CAPS;
            desc.ddsCaps.dwCaps = DDSCAPS_TEXTURE;
            for (unsigned i = 0; i < textureFormatCount; ++i) {
                desc.ddpfPixelFormat = textureFormat(i);
                if (cb(&desc, ctx) == D3DENUMRET_CANCEL)
                    break;
            }
            return DD_OK;
        };
    } else
        v.EnumTextureFormats = [](T *, LPD3DENUMPIXELFORMATSCALLBACK cb, void *ctx) {
            if (!cb)
                return DDERR_INVALIDPARAMS;
            for (unsigned i = 0; i < textureFormatCount; ++i) {
                auto f = textureFormat(i);
                if (cb(&f, ctx) == D3DENUMRET_CANCEL)
                    break;
            }
            return DD_OK;
        };
}
template <class T, class S, class F> void immediate(REFIID id) {
    auto &v = table<T>;
    static auto *iid = &id;
    v.GetRenderTarget = [](T *p, S **out) {
        if (!out)
            return DDERR_INVALIDPARAMS;
        return owner<Device>(p)->target->query(*iid, reinterpret_cast<void **>(out));
    };
    v.SetRenderState = [](T *p, D3DRENDERSTATETYPE k, DWORD x) {
        return renderState(owner<Device>(p), k, x);
    };
    v.GetRenderState = [](T *p, D3DRENDERSTATETYPE k, DWORD *x) {
        if (!x)
            return DDERR_INVALIDPARAMS;
        if (k == D3DRENDERSTATE_TEXTUREHANDLE) {
            auto *s = owner<Device>(p)->textures[0];
            *x = s ? s->handle : 0;
            return DD_OK;
        }
        return read(RD_RENDER, k, x);
    };
    v.SetTransform = [](T *, D3DTRANSFORMSTATETYPE k, D3DMATRIX *m) {
        return write(RD_TRANSFORM, matrixKey(k), m);
    };
    v.GetTransform = [](T *, D3DTRANSFORMSTATETYPE k, D3DMATRIX *m) {
        return read(RD_TRANSFORM, matrixKey(k), m);
    };
    v.MultiplyTransform = [](T *, D3DTRANSFORMSTATETYPE k, D3DMATRIX *m) {
        return write(RD_MULTIPLY, matrixKey(k), m);
    };
    v.DrawPrimitive = [](T *p, D3DPRIMITIVETYPE kind, F f, void *data, DWORD n, DWORD) {
        return render(owner<Device>(p), kind, format(f), data, n, nullptr, 0);
    };
    v.DrawIndexedPrimitive = [](T *p, D3DPRIMITIVETYPE kind, F f, void *data, DWORD n, WORD *idx, DWORD count,
                                DWORD) {
        if (!idx || !count)
            return DDERR_INVALIDPARAMS;
        return render(owner<Device>(p), kind, format(f), data, n, idx, count);
    };
}
unsigned sampler(DWORD k) { return k == 25 ? 3 : (k >= 13 && k <= 21 ? k - (k <= 14 ? 12 : 11) : 0); }
template <class T, class Texture> void textures(REFIID id) {
    auto &v = table<T>;
    static auto *iid = &id;
    v.ValidateDevice = [](T *p, DWORD *passes) {
        if (!passes)
            return DDERR_INVALIDPARAMS;
        auto *d = owner<Device>(p);
        // В D3D7 формат вершин приходит только при первом DrawPrimitive.
        // Для ранней проверки каскадов D3D9 нужен корректный вход вершин.
        if (!d->fvf) {
            constexpr DWORD initial = D3DFVF_XYZ | D3DFVF_NORMAL | D3DFVF_DIFFUSE | D3DFVF_TEX2;
            auto hr = send(RD_FVF, initial);
            if (FAILED(hr))
                return hr;
            d->fvf = initial;
        }
        return readState(RD_VALIDATE, 0, 0, passes, sizeof(DWORD));
    };
    v.SetTexture = [](T *p, DWORD stage, Texture *obj) {
        if (obj && obj->lpVtbl != &table<Texture>)
            return DDERR_INVALIDPARAMS;
        return bind(owner<Device>(p), stage, obj ? owner<Surface>(obj) : nullptr);
    };
    v.GetTexture = [](T *p, DWORD stage, Texture **out) {
        if (!out || stage >= 8)
            return DDERR_INVALIDPARAMS;
        *out = nullptr;
        auto *s = owner<Device>(p)->textures[stage];
        return s ? s->query(*iid, reinterpret_cast<void **>(out)) : DD_OK;
    };
    v.SetTextureStageState = [](T *, DWORD stage, D3DTEXTURESTAGESTATETYPE k, DWORD value) {
        if (stage >= 8) return DDERR_INVALIDPARAMS;
        if (k == D3DTSS_ADDRESS) {
            const auto hr = send(RD_SAMPLER, stage, 1, value);
            return FAILED(hr) ? hr : send(RD_SAMPLER, stage, 2, value);
        }
        // В DX7 ряд NONE/POINT/LINEAR начинается с 1, а в DX9 с 0.
        if (k == D3DTSS_MIPFILTER) {
            if (value < D3DTFP_NONE || value > D3DTFP_LINEAR)
                return DDERR_INVALIDPARAMS;
            --value;
        }
        unsigned s = sampler(k);
        return send(s ? RD_SAMPLER : RD_STAGE, stage, s ? s : DWORD(k), value);
    };
    v.GetTextureStageState = [](T *, DWORD stage, D3DTEXTURESTAGESTATETYPE k, DWORD *out) {
        if (stage >= 8) return DDERR_INVALIDPARAMS;
        unsigned s = k == D3DTSS_ADDRESS ? 1 : sampler(k);
        const auto hr = read(s ? RD_SAMPLER : RD_STAGE, stage, out, s ? s : DWORD(k));
        if (SUCCEEDED(hr) && k == D3DTSS_MIPFILTER)
            ++*out;
        return hr;
    };
}
} // namespace
void initDevices() {
    common<IDirect3DDevice, IDirect3D>(IID_IDirect3D);
    common<IDirect3DDevice2, IDirect3D2>(IID_IDirect3D2);
    common<IDirect3DDevice3, IDirect3D3>(IID_IDirect3D3);
    common<IDirect3DDevice7, IDirect3D7>(IID_IDirect3D7);
    immediate<IDirect3DDevice2, IDirectDrawSurface, D3DVERTEXTYPE>(IID_IDirectDrawSurface);
    immediate<IDirect3DDevice3, IDirectDrawSurface4, DWORD>(IID_IDirectDrawSurface4);
    immediate<IDirect3DDevice7, IDirectDrawSurface7, DWORD>(IID_IDirectDrawSurface7);
    textures<IDirect3DDevice3, IDirect3DTexture2>(IID_IDirect3DTexture2);
    textures<IDirect3DDevice7, IDirectDrawSurface7>(IID_IDirectDrawSurface7);
    auto &v = table<IDirect3DDevice7>;
    connectBlocks();
    v.Clear = [](IDirect3DDevice7 *, DWORD n, D3DRECT *rects, DWORD flags, DWORD color, float z,
                 DWORD stencil) { return clear(flags, color, z, stencil, n, rects); };
    v.SetViewport = [](IDirect3DDevice7 *p, D3DVIEWPORT7 *a) { return setArea(owner<Device>(p), a); };
    v.GetViewport = [](IDirect3DDevice7 *, D3DVIEWPORT7 *a) {
        return read(RD_VIEWPORT, 0, a);
    };
    v.SetMaterial = [](IDirect3DDevice7 *, D3DMATERIAL7 *m) { return write(RD_MATERIAL, 0, m); };
    v.GetMaterial = [](IDirect3DDevice7 *, D3DMATERIAL7 *m) { return read(RD_MATERIAL, 0, m); };
    v.SetLight = [](IDirect3DDevice7 *, DWORD i, D3DLIGHT7 *l) { return write(RD_LIGHT, i, l); };
    v.GetLight = [](IDirect3DDevice7 *, DWORD i, D3DLIGHT7 *l) { return read(RD_LIGHT, i, l); };
    v.LightEnable = [](IDirect3DDevice7 *, DWORD i, BOOL enable) {
        return send(RD_ENABLE_LIGHT, i, enable != FALSE);
    };
    v.GetLightEnable = [](IDirect3DDevice7 *, DWORD i, BOOL *out) { return read(RD_ENABLE_LIGHT, i, out); };
    v.SetClipPlane = [](IDirect3DDevice7 *, DWORD i, float *p) {
        const unsigned args[]{RD_CLIP, i};
        return submit(args, 2, p, 16);
    };
    v.GetClipPlane = [](IDirect3DDevice7 *, DWORD i, float *p) { return readState(RD_CLIP, i, 0, p, 16); };
}
} // namespace rse7
