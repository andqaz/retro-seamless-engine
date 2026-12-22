// Представления уровней текстур и обратного буфера D3D9. Собственные
// интерфейсы поверхностей удерживают текстуру только при внешних ссылках.
// Привязка устройства учитывается независимо от внешнего счётчика COM.
#include "private_data.hpp"
#include "back_lock.hpp"
#include "texture_slots.hpp"

namespace {
using Surface9 = IDirect3DSurface9;
using Device = IDirect3DDevice9;
IDirect3DSurface9Vtbl table;
struct Surface {
    Surface9 api;
    ULONG refs;
    Texture *parent;
    UINT level;
    DWORD priority;
};
Surface views[textureSlots][rse_texture::maxLevels];
Texture *active[maxColorTargets];
D3DSURFACE_DESC back;
UINT backCount, boundPage;
BackLock access;
Surface *view(Surface9 *obj) { return reinterpret_cast<Surface *>(obj); }
HRESULT get(Texture *t, UINT level, Surface9 **out) {
    if (!out || (t && level >= t->layout.count))
        return D3DERR_INVALIDCALL;
    auto &s = views[t ? unsigned(t - slots) : 0][level];
    if (!s.refs) {
        s.api.lpVtbl = &table;
        s.parent = t;
        s.level = level;
        s.priority = 0;
        if (t)
            textureTable.AddRef(&t->object);
        else
            retainDevice();
    }
    ++s.refs;
    *out = &s.api;
    return S_OK;
}
bool valid(Surface9 *obj) {
    return obj && obj->lpVtbl == &table && view(obj)->refs &&
           (!view(obj)->parent || view(obj)->parent->target);
}
unsigned handle(Surface9 *obj) {
    auto *t = view(obj)->parent;
    return t ? unsigned(t - slots) : view(obj)->level ? secondBackBuffer : 0;
}
HRESULT WINAPI describe(Surface9 *obj, D3DSURFACE_DESC *desc) {
    if (!desc)
        return D3DERR_INVALIDCALL;
    auto *s = view(obj);
    if (s->parent)
        return textureTable.GetLevelDesc(&s->parent->object, s->level, desc);
    *desc = back;
    return S_OK;
}
void surfaceMethods() {
    table.QueryInterface = [](Surface9 *s, REFIID id, void **out) {
        if (id == __uuidof(IDirect3DResource9))
            return query(s, __uuidof(Surface9), out);
        return query(s, id, out);
    };
    table.AddRef = [](Surface9 *s) { return ++view(s)->refs; };
    table.Release = [](Surface9 *obj) {
        auto *s = view(obj);
        const auto refs = --s->refs;
        if (!refs) {
            metadata::clear(obj);
            if (s->parent)
                textureTable.Release(&s->parent->object);
            else {
                access.discard();
                releaseDevice();
            }
        }
        return refs;
    };
    table.GetDevice = [](Surface9 *, Device **out) {
        if (!out)
            return D3DERR_INVALIDCALL;
        *out = retainDevice();
        return S_OK;
    };
    table.GetType = [](Surface9 *) { return D3DRTYPE_SURFACE; };
    table.GetContainer = [](Surface9 *obj, REFIID id, void **out) {
        auto *t = view(obj)->parent;
        if (t)
            return textureTable.QueryInterface(&t->object, id, out);
        auto *device = retainDevice();
        auto hr = deviceTable.QueryInterface(device, id, out);
        releaseDevice();
        return hr;
    };
    table.GetDesc = describe;
    table.LockRect = [](Surface9 *obj, D3DLOCKED_RECT *rect, const RECT *r, DWORD flags) {
        auto *s = view(obj);
        return s->parent ? textureTable.LockRect(&s->parent->object, s->level, rect, r, flags)
                         : access.lock(obj, back, rect, r, flags);
    };
    table.UnlockRect = [](Surface9 *obj) {
        auto *s = view(obj);
        return s->parent ? textureTable.UnlockRect(&s->parent->object, s->level) : access.unlock(obj);
    };
    table.GetPriority = [](Surface9 *s) { return view(s)->priority; };
    table.SetPriority = [](Surface9 *s, DWORD value) {
        auto old = view(s)->priority;
        view(s)->priority = value;
        return old;
    };
    table.PreLoad = [](Surface9 *obj) {
        auto *t = view(obj)->parent;
        if (t)
            textureTable.PreLoad(&t->object);
    };
    metadata::connect<Surface9>(table);
    table.GetDC = [](Surface9 *, HDC *) { return D3DERR_NOTAVAILABLE; };
    table.ReleaseDC = [](Surface9 *, HDC) { return D3DERR_INVALIDCALL; };
}
} // namespace

HRESULT lockCopyTarget(IDirect3DSurface9 *obj, D3DLOCKED_RECT *out, const RECT *area) {
    if (obj->lpVtbl != &table)
        return obj->lpVtbl->LockRect(obj, out, area, 0);
    auto *s = view(obj);
    if (!s->parent)
        return D3DERR_INVALIDCALL;
    return lockTextureArea(&s->parent->object, s->level, out, area, 0, true);
}

bool getOutput(IDirect3DSurface9 *obj, unsigned &id, D3DSURFACE_DESC &desc) {
    if (!valid(obj) || (!view(obj)->parent && backLocked()) || FAILED(describe(obj, &desc)))
        return false;
    id = handle(obj);
    return true;
}
bool targetsHeld() {
    if (views[0][0].refs || views[0][1].refs)
        return true;
    for (const auto &t : slots)
        if (t.refs && t.pool==D3DPOOL_DEFAULT)
            return true;
    return false;
}
void unbindTarget() {
    for (unsigned i = maxColorTargets; i-- > 0;) {
        if (!active[i])
            continue;
        command(RD_TARGET, 0, i);
        bindTexture(active[i], nullptr);
    }
}
bool backLocked() { return access.copy != nullptr; }
void setBackBuffer(UINT w, UINT h, D3DMULTISAMPLE_TYPE samples, DWORD flags, UINT count) {
    backCount = count;
    boundPage = 0;
    access.enabled = (flags & D3DPRESENTFLAG_LOCKABLE_BACKBUFFER) != 0;
    back = {D3DFMT_X8R8G8B8, D3DRTYPE_SURFACE, D3DUSAGE_RENDERTARGET, D3DPOOL_DEFAULT, samples, 0, w, h};
    describeDepth(w,h,samples);
}
void initSurfaces() {
    surfaceMethods();
    initDepth();
    initPlainSurfaces();
    textureTable.GetSurfaceLevel = [](IDirect3DTexture9 *obj, UINT level, Surface9 **out) {
        return get(texture(obj), level, out);
    };
    auto &v = deviceTable;
    v.GetNumberOfSwapChains = [](Device *) { return 1u; };
    v.GetDisplayMode = [](Device *, UINT chain, D3DDISPLAYMODE *out) {
        if (chain || !out)
            return D3DERR_INVALIDCALL;
        *out = {back.Width, back.Height, 60, back.Format};
        return S_OK;
    };
    v.GetBackBuffer = [](Device *, UINT chain, UINT index, D3DBACKBUFFER_TYPE type, Surface9 **out) {
        if (chain || index >= backCount || type != D3DBACKBUFFER_TYPE_MONO)
            return D3DERR_INVALIDCALL;
        return get(nullptr, index, out);
    };
    v.GetRenderTarget = [](Device *, DWORD slot, Surface9 **out) {
        if (!out || slot >= maxColorTargets)
            return D3DERR_INVALIDCALL;
        *out = nullptr;
        return slot && !active[slot] ? D3DERR_NOTFOUND : get(active[slot], slot ? 0 : boundPage, out);
    };
    v.SetRenderTarget = [](Device *, DWORD slot, Surface9 *obj) {
        if (slot >= maxColorTargets || (!obj && !slot) || (obj && !valid(obj)) ||
            (slot && obj && !view(obj)->parent))
            return D3DERR_INVALIDCALL;
        const auto hr = command(RD_TARGET, obj ? handle(obj) : 0u, slot);
        if (SUCCEEDED(hr)) {
            bindTexture(active[slot], obj ? view(obj)->parent : nullptr);
            if (slot)
                return hr;
            boundPage = view(obj)->parent ? 0 : view(obj)->level;
        }
        return hr;
    };
    v.CreateRenderTarget = [](Device *d, UINT w, UINT h, D3DFORMAT fmt, D3DMULTISAMPLE_TYPE multi,
                              DWORD quality, BOOL lock, Surface9 **out, HANDLE *shared) {
        if (!out || multi || quality || lock || shared)
            return D3DERR_INVALIDCALL;
        IDirect3DTexture9 *t = nullptr;
        HRESULT hr =
            deviceTable.CreateTexture(d, w, h, 1, D3DUSAGE_RENDERTARGET, fmt, D3DPOOL_DEFAULT, &t, nullptr);
        if (FAILED(hr))
            return hr;
        hr = get(texture(t), 0, out);
        textureTable.Release(t);
        return hr;
    };
    v.ColorFill = [](Device *, Surface9 *obj, const RECT *area, D3DCOLOR color) {
        if (!valid(obj))
            return D3DERR_INVALIDCALL;
        if (area)
            return command(RD_FILL, handle(obj), color, area->left, area->top, area->right, area->bottom);
        return command(RD_FILL, handle(obj), color);
    };
    v.StretchRect = [](Device *, Surface9 *from, const RECT *a, Surface9 *to, const RECT *b,
                       D3DTEXTUREFILTERTYPE type) {
        if (!valid(from) || !valid(to))
            return D3DERR_INVALIDCALL;
        if (a || b) {
            D3DSURFACE_DESC src, dst;
            describe(from, &src);
            describe(to, &dst);
            RECT x = a ? *a : RECT{0, 0, LONG(src.Width), LONG(src.Height)};
            RECT y = b ? *b : RECT{0, 0, LONG(dst.Width), LONG(dst.Height)};
            return command(RD_STRETCH, handle(from), handle(to), type, x.left, x.top, x.right, x.bottom,
                           y.left, y.top, y.right, y.bottom);
        }
        return command(RD_STRETCH, handle(from), handle(to), type);
    };
}
