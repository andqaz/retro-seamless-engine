/**
 * Перечисление аппаратного Direct3D и параметры фиксированного конвейера.
 * Сохраняет размеры старых D3DDEVICEDESC и связывает версию фабрики с
 * соответствующей поверхностью и интерфейсом устройства.
 */
#include "legacy7.hpp"
namespace rse7 {
namespace {
template <class T> void describe(T *c) {
    c->dwDevCaps = D3DDEVCAPS_FLOATTLVERTEX | D3DDEVCAPS_DRAWPRIMTLVERTEX | D3DDEVCAPS_HWRASTERIZATION |
                   D3DDEVCAPS_TEXTUREVIDEOMEMORY | D3DDEVCAPS_TEXTURESYSTEMMEMORY |
                   D3DDEVCAPS_EXECUTESYSTEMMEMORY | D3DDEVCAPS_TLVERTEXSYSTEMMEMORY;
    auto &p = c->dpcTriCaps;
    p.dwSize = sizeof(p);
    p.dwMiscCaps = D3DPMISCCAPS_CULLNONE | D3DPMISCCAPS_CULLCW | D3DPMISCCAPS_CULLCCW;
    p.dwRasterCaps = D3DPRASTERCAPS_ZTEST | D3DPRASTERCAPS_FOGVERTEX;
    p.dwZCmpCaps = p.dwAlphaCmpCaps = 0xff;
    p.dwSrcBlendCaps = p.dwDestBlendCaps = D3DPBLENDCAPS_ZERO | D3DPBLENDCAPS_ONE | D3DPBLENDCAPS_SRCALPHA |
                                           D3DPBLENDCAPS_INVSRCALPHA | D3DPBLENDCAPS_DESTCOLOR |
                                           D3DPBLENDCAPS_SRCCOLOR | D3DPBLENDCAPS_INVSRCCOLOR |
                                           D3DPBLENDCAPS_INVDESTCOLOR | D3DPBLENDCAPS_DESTALPHA |
                                           D3DPBLENDCAPS_INVDESTALPHA;
    p.dwShadeCaps = D3DPSHADECAPS_COLORGOURAUDRGB | D3DPSHADECAPS_ALPHAGOURAUDBLEND;
    p.dwTextureCaps = D3DPTEXTURECAPS_PERSPECTIVE | D3DPTEXTURECAPS_ALPHA;
    p.dwTextureFilterCaps = D3DPTFILTERCAPS_NEAREST | D3DPTFILTERCAPS_LINEAR | D3DPTFILTERCAPS_MINFPOINT |
                            D3DPTFILTERCAPS_MAGFPOINT | D3DPTFILTERCAPS_MINFLINEAR |
                            D3DPTFILTERCAPS_MAGFLINEAR;
    p.dwTextureAddressCaps = D3DPTADDRESSCAPS_WRAP | D3DPTADDRESSCAPS_CLAMP;
    p.dwTextureBlendCaps = D3DPTBLENDCAPS_MODULATE | D3DPTBLENDCAPS_COPY;
    c->dpcLineCaps = p;
    c->dwDeviceRenderBitDepth = DDBD_16 | DDBD_32;
    c->dwDeviceZBufferBitDepth = DDBD_16 | DDBD_24 | DDBD_32;
    c->dwStencilCaps = D3DSTENCILCAPS_KEEP | D3DSTENCILCAPS_ZERO | D3DSTENCILCAPS_REPLACE |
                       D3DSTENCILCAPS_INCRSAT | D3DSTENCILCAPS_DECRSAT | D3DSTENCILCAPS_INVERT |
                       D3DSTENCILCAPS_INCR | D3DSTENCILCAPS_DECR;
    c->dwMinTextureWidth = c->dwMinTextureHeight = 1;
    c->dwMaxTextureWidth = c->dwMaxTextureHeight = textureExtent;
    c->dwMaxTextureAspectRatio = textureExtent;
    c->dwTextureOpCaps = D3DTEXOPCAPS_MODULATE | D3DTEXOPCAPS_SELECTARG1 | D3DTEXOPCAPS_SELECTARG2 |
                         D3DTEXOPCAPS_ADD | D3DTEXOPCAPS_DISABLE | D3DTEXOPCAPS_BLENDTEXTUREALPHA |
                         D3DTEXOPCAPS_BLENDCURRENTALPHA | D3DTEXOPCAPS_BLENDDIFFUSEALPHA |
                         D3DTEXOPCAPS_MODULATE2X | D3DTEXOPCAPS_MODULATE4X;
    c->wMaxTextureBlendStages = c->wMaxSimultaneousTextures = 8;
    c->dwFVFCaps = 8;
}
bool hardware(REFCLSID id) { return id == IID_IDirect3DHALDevice; }
template <class S, class D> HRESULT create(REFCLSID id, S *s, D **out, REFIID iid) {
    if (!s || !out || s->lpVtbl != &table<S>)
        return DDERR_INVALIDPARAMS;
    *out = nullptr;
    if (!hardware(id))
        return DDERR_NODIRECTDRAWHW;
    return openDevice(owner<Surface>(s), iid, reinterpret_cast<void **>(out));
}
HRESULT formats(REFCLSID id, LPD3DENUMPIXELFORMATSCALLBACK cb, void *ctx) {
    if (!cb || !hardware(id))
        return DDERR_INVALIDPARAMS;
    DDPIXELFORMAT fmt{};
    fmt.dwSize = sizeof(fmt);
    fmt.dwFlags = DDPF_ZBUFFER;
    fmt.dwZBufferBitDepth = 16;
    fmt.dwZBitMask = 0xffff;
    if (cb(&fmt, ctx) != D3DENUMRET_CANCEL) {
        fmt.dwZBufferBitDepth = 24;
        fmt.dwZBitMask = 0xffffff;
        if (cb(&fmt, ctx) == D3DENUMRET_CANCEL)
            return DD_OK;
        // D24S8 на хосте хранит трафарет в младшем байте.
        fmt.dwFlags = DDPF_ZBUFFER | DDPF_STENCILBUFFER;
        fmt.dwZBufferBitDepth = 32;
        fmt.dwStencilBitDepth = 8;
        fmt.dwZBitMask = 0xffffff00;
        fmt.dwStencilBitMask = 0xff;
        cb(&fmt, ctx);
    }
    return DD_OK;
}
template <class T, class V> void legacy(REFIID viewId) {
    auto &v = init<T, Draw>();
    static auto *view = &viewId;
    v.CreateViewport = [](T *, V **out, IUnknown *outer) {
        return outer ? CLASS_E_NOAGGREGATION : createView(*view, reinterpret_cast<void **>(out));
    };
    v.EnumDevices = [](T *, LPD3DENUMDEVICESCALLBACK cb, void *ctx) {
        if (!cb)
            return DDERR_INVALIDPARAMS;
        D3DDEVICEDESC hw, sw;
        hw.dwSize = sw.dwSize = sizeof(hw);
        capabilities(&hw, &sw);
        GUID id = IID_IDirect3DHALDevice;
        char description[] = "RSE Direct3D HAL", name[] = "RSE";
        cb(&id, description, name, &hw, &sw, ctx);
        return DD_OK;
    };
}
} // namespace
HRESULT capabilities(D3DDEVICEDESC7 *c) {
    if (!c)
        return DDERR_INVALIDPARAMS;
    __stosb(reinterpret_cast<BYTE *>(c), 0, sizeof(*c));
    describe(c);
    c->deviceGUID = IID_IDirect3DHALDevice;
    c->dwMaxActiveLights = maxLights;
    c->wMaxUserClipPlanes = maxClipPlanes;
    return DD_OK;
}
HRESULT capabilities(D3DDEVICEDESC *hw, D3DDEVICEDESC *sw) {
    if (!hw && !sw)
        return DDERR_INVALIDPARAMS;
    D3DDEVICEDESC desc;
    __stosb(reinterpret_cast<BYTE *>(&desc), 0, sizeof(desc));
    if (sw) {
        if (sw->dwSize < 4 || sw->dwSize > sizeof(desc))
            return DDERR_INVALIDPARAMS;
        desc.dwSize = sw->dwSize;
        __movsb(reinterpret_cast<BYTE *>(sw), reinterpret_cast<BYTE *>(&desc), desc.dwSize);
    }
    if (hw) {
        if (hw->dwSize < 4 || hw->dwSize > sizeof(desc))
            return DDERR_INVALIDPARAMS;
        describe(&desc);
        desc.dwSize = hw->dwSize;
        desc.dwFlags = D3DDD_COLORMODEL | D3DDD_DEVCAPS | D3DDD_LINECAPS | D3DDD_TRICAPS |
                       D3DDD_DEVICERENDERBITDEPTH | D3DDD_DEVICEZBUFFERBITDEPTH | D3DDD_MAXVERTEXCOUNT |
                       D3DDD_MAXBUFFERSIZE;
        desc.dcmColorModel = D3DCOLOR_RGB;
        desc.dwMaxVertexCount = 65535;
        desc.dwMaxBufferSize = 4u << 20;
        __movsb(reinterpret_cast<BYTE *>(hw), reinterpret_cast<BYTE *>(&desc), desc.dwSize);
    }
    return DD_OK;
}
void initFactories() {
    legacy<IDirect3D, IDirect3DViewport>(IID_IDirect3DViewport);
    legacy<IDirect3D2, IDirect3DViewport2>(IID_IDirect3DViewport2);
    legacy<IDirect3D3, IDirect3DViewport3>(IID_IDirect3DViewport3);
    table<IDirect3D2>.CreateDevice = [](IDirect3D2 *, REFCLSID id, IDirectDrawSurface *s,
                                        IDirect3DDevice2 **out) {
        return create(id, s, out, IID_IDirect3DDevice2);
    };
    table<IDirect3D3>.CreateDevice = [](IDirect3D3 *, REFCLSID id, IDirectDrawSurface4 *s,
                                        IDirect3DDevice3 **out, IUnknown *outer) {
        return outer ? CLASS_E_NOAGGREGATION : create(id, s, out, IID_IDirect3DDevice3);
    };
    table<IDirect3D3>.EnumZBufferFormats = [](IDirect3D3 *, REFCLSID id, LPD3DENUMPIXELFORMATSCALLBACK cb,
                                              void *ctx) { return formats(id, cb, ctx); };
    auto &v = init<IDirect3D7, Draw>();
    v.CreateDevice = [](IDirect3D7 *, REFCLSID id, IDirectDrawSurface7 *s, IDirect3DDevice7 **out) {
        return create(id, s, out, IID_IDirect3DDevice7);
    };
    v.EnumZBufferFormats = [](IDirect3D7 *, REFCLSID id, LPD3DENUMPIXELFORMATSCALLBACK cb, void *ctx) {
        return formats(id, cb, ctx);
    };
    v.EnumDevices = [](IDirect3D7 *, LPD3DENUMDEVICESCALLBACK7 cb, void *ctx) {
        if (!cb)
            return DDERR_INVALIDPARAMS;
        D3DDEVICEDESC7 caps;
        capabilities(&caps);
        char description[] = "RSE Direct3D HAL", name[] = "RSE";
        cb(description, name, &caps, ctx);
        return DD_OK;
    };
}
} // namespace rse7
