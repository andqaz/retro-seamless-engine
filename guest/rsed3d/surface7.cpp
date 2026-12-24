/**
 * Интерфейсы IDirectDrawSurface и IDirect3DTexture для версий DirectX 1–7.
 * Реализуют владение цепочкой вывода, блокировку пикселей и копирование
 * прямоугольников без передачи гостевых указателей в VMM.
 */
#include "legacy7.hpp"

namespace rse7 {
HRESULT Surface::query(REFIID id, void **out) {
    if (id == unknown || id == IID_IDirectDrawSurface)
        return expose(s, this, out);
    if (id == IID_IDirectDrawSurface2)
        return expose(s2, this, out);
    if (id == IID_IDirectDrawSurface3)
        return expose(s3, this, out);
    if (id == IID_IDirectDrawSurface4)
        return expose(s4, this, out);
    if (id == IID_IDirectDrawSurface7)
        return expose(s7, this, out);
    if (caps & DDSCAPS_TEXTURE) {
        if (id == IID_IDirect3DTexture)
            return expose(t, this, out);
        if (id == IID_IDirect3DTexture2)
            return expose(t2, this, out);
    }
    if (id == IID_IDirect3DHALDevice)
        return openDevice(this, IID_IDirect3DDevice, out);
    return E_NOINTERFACE;
}
namespace {
template <class Desc> HRESULT describe(Surface *s, Desc *out) {
    if (!out || out->dwSize != sizeof(*out))
        return DDERR_INVALIDPARAMS;
    __stosb(reinterpret_cast<BYTE *>(out), 0, sizeof(*out));
    out->dwSize = sizeof(*out);
    out->dwFlags = DDSD_WIDTH | DDSD_HEIGHT | DDSD_PITCH | DDSD_CAPS | DDSD_PIXELFORMAT;
    out->dwWidth = s->width;
    out->dwHeight = s->height;
    out->lPitch = s->pitch;
    out->ddpfPixelFormat = s->format;
    out->ddsCaps.dwCaps = s->caps;
    if (s->keys & DDCKEY_SRCBLT) {
        out->dwFlags |= DDSD_CKSRCBLT;
        out->ddckCKSrcBlt = s->sourceKey;
    }
    if (s->keys & DDCKEY_DESTBLT) {
        out->dwFlags |= DDSD_CKDESTBLT;
        out->ddckCKDestBlt = s->destKey;
    }
    if (s->keys & DDCKEY_SRCOVERLAY) {
        out->dwFlags |= DDSD_CKSRCOVERLAY;
        out->ddckCKSrcOverlay = s->overlaySourceKey;
    }
    if (s->keys & DDCKEY_DESTOVERLAY) {
        out->dwFlags |= DDSD_CKDESTOVERLAY;
        out->ddckCKDestOverlay = s->overlayDestKey;
    }
    if (s->back) {
        out->dwFlags |= DDSD_BACKBUFFERCOUNT;
        out->dwBackBufferCount = 1;
    }
    return DD_OK;
}
template <class T, class Desc, class Caps, class Region> void connect(REFIID id) {
    static const GUID *sid = &id;
    auto &v = init<T, Surface>();
    v.GetSurfaceDesc = [](T *p, Desc *out) { return describe(owner<Surface>(p), out); };
    v.GetPixelFormat = [](T *p, DDPIXELFORMAT *out) {
        if (!out || out->dwSize != sizeof(*out))
            return DDERR_INVALIDPARAMS;
        *out = owner<Surface>(p)->format;
        return DD_OK;
    };
    v.GetCaps = [](T *p, Caps *out) {
        if (!out)
            return DDERR_INVALIDPARAMS;
        *out = {};
        out->dwCaps = owner<Surface>(p)->caps;
        return DD_OK;
    };
    v.GetDC = [](T *p, HDC *out) { return acquireDC(owner<Surface>(p), out); };
    v.ReleaseDC = [](T *p, HDC dc) { return releaseDC(owner<Surface>(p), dc); };
    v.SetClipper = [](T *p, IDirectDrawClipper *c) { return attachClipper(owner<Surface>(p), c); };
    v.GetClipper = [](T *p, IDirectDrawClipper **out) -> HRESULT {
        if (!out) return DDERR_INVALIDPARAMS;
        *out = owner<Surface>(p)->clipper;
        if (!*out) return DDERR_NOCLIPPERATTACHED;
        (*out)->lpVtbl->AddRef(*out);
        return DD_OK;
    };
    v.SetPalette = [](T *p, IDirectDrawPalette *pal) { return attachPalette(owner<Surface>(p), pal); };
    v.GetPalette = [](T *p, IDirectDrawPalette **out) {
        if (!out)
            return DDERR_INVALIDPARAMS;
        *out = nullptr;
        auto *pal = effectivePalette(owner<Surface>(p));
        return pal ? pal->query(IID_IDirectDrawPalette, reinterpret_cast<void **>(out))
                   : DDERR_NOPALETTEATTACHED;
    };
    v.Lock = [](T *p, RECT *r, Desc *out, DWORD flags, HANDLE) {
        auto *s = owner<Surface>(p);
        if (s->locked)
            return DDERR_SURFACEBUSY;
        if (r && !valid(s, *r))
            return DDERR_INVALIDRECT;
        auto hr = describe(s, out);
        if (FAILED(hr))
            return hr;
        if (active && s == active->target && !s->dirty && (!(flags & DDLOCK_DISCARDCONTENTS) || r)) {
            hr = transfer(s, true);
            if (FAILED(hr))
                return hr;
        }
        s->locked = true;
        s->readOnly = (flags & DDLOCK_READONLY) != 0;
        out->dwFlags |= DDSD_LPSURFACE;
        out->lpSurface = s->data + (r ? r->top * s->pitch + r->left * (s->format.dwRGBBitCount / 8) : 0);
        return DD_OK;
    };
    v.Unlock = [](T *p, Region) {
        auto *s = owner<Surface>(p);
        if (!s->locked || s->dc)
            return DDERR_NOTLOCKED;
        s->locked = false;
        if (s->readOnly && !s->refreshOnUnlock)
            return DD_OK;
        s->refreshOnUnlock = false;
        return changed(s);
    };
    v.IsLost = [](T *p) { return owner<Surface>(p)->data ? DD_OK : DDERR_SURFACELOST; };
    v.Restore = v.IsLost;
    v.GetAttachedSurface = [](T *p, Caps *caps, T **out) {
        if (!caps || !out)
            return DDERR_INVALIDPARAMS;
        *out = nullptr;
        auto *s = owner<Surface>(p);
        auto *attached = caps->dwCaps & DDSCAPS_ZBUFFER ? s->depth : s->back;
        if (!attached || (attached->caps & caps->dwCaps) != caps->dwCaps)
            return DDERR_NOTFOUND;
        return attached->query(*sid, reinterpret_cast<void **>(out));
    };
    v.AddAttachedSurface = [](T *p, T *other) {
        auto *s = owner<Surface>(p);
        if (!other || p == other)
            return DDERR_INVALIDPARAMS;
        auto *a = owner<Surface>(other);
        if (!(a->caps & DDSCAPS_ZBUFFER) || (s->caps & DDSCAPS_ZBUFFER) || s->depth || a->draw != s->draw ||
            a->width != s->width || a->height != s->height)
            return DDERR_CANNOTATTACHSURFACE;
        ++a->refs;
        s->depth = a;
        return DD_OK;
    };
    v.DeleteAttachedSurface = [](T *p, DWORD, T *other) {
        auto *s = owner<Surface>(p);
        if (!other || s->depth != owner<Surface>(other))
            return DDERR_NOTFOUND;
        drop(s->depth);
        s->depth = nullptr;
        return DD_OK;
    };
    v.SetColorKey = [](T *p, DWORD flags, DDCOLORKEY *key) { return owner<Surface>(p)->setKey(flags, key); };
    v.GetColorKey = [](T *p, DWORD mode, DDCOLORKEY *key) {
        if (!key || !owner<Surface>(p)->colorKey(mode))
            return DDERR_INVALIDPARAMS;
        auto *s = owner<Surface>(p);
        if (!(s->keys & mode))
            return DDERR_NOCOLORKEY;
        *key = *s->colorKey(mode);
        return DD_OK;
    };
    v.UpdateOverlay = [](T *p, RECT *from, T *dst, RECT *to, DWORD flags, DDOVERLAYFX *fx) {
        if (dst && dst->lpVtbl != &table<T>)
            return DDERR_INVALIDOBJECT;
        return updateOverlay(owner<Surface>(p), from, dst ? owner<Surface>(dst) : nullptr, to, flags, fx);
    };
    v.SetOverlayPosition = [](T *p, LONG x, LONG y) { return moveOverlay(owner<Surface>(p), x, y); };
    v.GetOverlayPosition = [](T *p, LONG *x, LONG *y) {
        auto *s = owner<Surface>(p);
        if (!x || !y)
            return DDERR_INVALIDPARAMS;
        if (!(s->caps & DDSCAPS_OVERLAY))
            return DDERR_NOTAOVERLAYSURFACE;
        const auto &overlay = s->draw->overlay;
        if (overlay.source != s)
            return DDERR_OVERLAYNOTVISIBLE;
        *x = overlay.to.left;
        *y = overlay.to.top;
        return DD_OK;
    };
    v.Blt = [](T *p, RECT *r, T *src, RECT *from, DWORD flags, DDBLTFX *fx) {
        return copy(owner<Surface>(p), r, src ? owner<Surface>(src) : nullptr, from, flags, fx);
    };
    v.BltFast = [](T *p, DWORD x, DWORD y, T *src, RECT *from, DWORD flags) {
        if (owner<Surface>(p)->clipper) return DDERR_BLTFASTCANTCLIP;
        if (!src || x > screenExtent || y > 1536 ||
            flags & ~(DDBLTFAST_SRCCOLORKEY | DDBLTFAST_DESTCOLORKEY | DDBLTFAST_WAIT | DDBLTFAST_DONOTWAIT))
            return DDERR_INVALIDPARAMS;
        auto *s = owner<Surface>(src);
        auto b = from ? *from : full(s);
        if (!valid(s, b))
            return DDERR_INVALIDRECT;
        RECT area{LONG(x), LONG(y), LONG(x) + b.right - b.left, LONG(y) + b.bottom - b.top};
        DWORD keys = flags & DDBLTFAST_SRCCOLORKEY ? DDBLT_KEYSRC : 0;
        if (flags & DDBLTFAST_DESTCOLORKEY)
            keys |= DDBLT_KEYDEST;
        return copy(owner<Surface>(p), &area, s, &b, keys, nullptr);
    };
    v.Flip = [](T *p, T *other, DWORD) {
        auto *s = owner<Surface>(p);
        if (!s->back || (other && owner<Surface>(other) != s->back))
            return DDERR_NOTFLIPPABLE;
        return flip(s);
    };
    v.GetFlipStatus = [](T *p, DWORD) { return owner<Surface>(p)->locked ? DDERR_WASSTILLDRAWING : DD_OK; };
    v.GetBltStatus = v.GetFlipStatus;
}
template <class T, class D> void texture() {
    auto &v = init<T, Surface>();
    v.GetHandle = [](T *p, D *d, DWORD *out) {
        if (!d || !out || owner<Device>(d) != active)
            return DDERR_INVALIDPARAMS;
        *out = owner<Surface>(p)->handle;
        return DD_OK;
    };
    v.Load = [](T *p, T *other) {
        return other ? copy(owner<Surface>(p), nullptr, owner<Surface>(other), nullptr, 0, nullptr)
                     : DDERR_INVALIDPARAMS;
    };
}
} // namespace
void initSurfaces() {
    connect<IDirectDrawSurface, DDSURFACEDESC, DDSCAPS, void *>(IID_IDirectDrawSurface);
    connect<IDirectDrawSurface2, DDSURFACEDESC, DDSCAPS, void *>(IID_IDirectDrawSurface2);
    connect<IDirectDrawSurface3, DDSURFACEDESC, DDSCAPS, void *>(IID_IDirectDrawSurface3);
    connect<IDirectDrawSurface4, DDSURFACEDESC2, DDSCAPS2, RECT *>(IID_IDirectDrawSurface4);
    connect<IDirectDrawSurface7, DDSURFACEDESC2, DDSCAPS2, RECT *>(IID_IDirectDrawSurface7);
    texture<IDirect3DTexture, IDirect3DDevice>();
    texture<IDirect3DTexture2, IDirect3DDevice2>();
}
} // namespace rse7
