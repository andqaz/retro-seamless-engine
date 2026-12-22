/**
 * Объекты ресурсов Direct3D 8. Возвращают владельца через обёртки COM,
 * переводят описания поверхностей и сохраняют правила Lock и Release D3D9.
 */
#include "legacy8.hpp"
#include "texture_layout.h"

namespace legacy8 {
struct Description {
    D3DFORMAT format;
    D3DRESOURCETYPE type;
    DWORD usage;
    D3DPOOL pool;
    UINT size;
    D3DMULTISAMPLE_TYPE samples;
    UINT width, height;
};
static HRESULT describe(HRESULT hr, const D3DSURFACE_DESC &d, Description *out) {
    if (FAILED(hr))
        return hr;
    if (!out)
        return D3DERR_INVALIDCALL;
    const unsigned unit = d.Format == D3DFMT_D16     ? 2
                          : d.Format == D3DFMT_D24S8 ? 4
                                                     : rse_texture::unit(d.Format);
    const unsigned block = unit >= 8 ? 4 : 1;
    const unsigned size = ((d.Width + block - 1) / block) * ((d.Height + block - 1) / block) * unit;
    *out = {d.Format, d.Type, d.Usage, d.Pool, size, d.MultiSampleType, d.Width, d.Height};
    return S_OK;
}
template <class T> static HRESULT WINAPI owner(Proxy<T> *p, D **out) {
    Device *d = nullptr;
    auto hr = p->inner->lpVtbl->GetDevice(p->inner, &d);
    return wrap(hr, d, out);
}
static HRESULT WINAPI surfaceDesc(Proxy<Surface> *s, Description *out) {
    D3DSURFACE_DESC d;
    const auto hr = s->inner->lpVtbl->GetDesc(s->inner, &d);
    return describe(hr, d, out);
}
template <class T> static HRESULT WINAPI levelDesc(Proxy<T> *t, UINT level, Description *out) {
    D3DSURFACE_DESC d;
    const auto hr = t->inner->lpVtbl->GetLevelDesc(t->inner, level, &d);
    return describe(hr, d, out);
}
static HRESULT WINAPI levelSurface(Proxy<Texture> *t, UINT level, Proxy<Surface> **out) {
    Surface *s = nullptr;
    auto hr = textureTable.GetSurfaceLevel(t->inner, level, &s);
    return wrap(hr, s, out);
}
template <class T, class Child> static HRESULT parent(Proxy<Child> *p, REFIID id, void **out) {
    void *inner = nullptr;
    auto hr = p->inner->lpVtbl->GetContainer(p->inner, __uuidof(T), &inner);
    if (FAILED(hr))
        return hr;
    Proxy<T> *t = nullptr;
    hr = wrap(hr, static_cast<T *>(inner), &t);
    if (SUCCEEDED(hr)) {
        hr = identity(t, id, out);
        release(t);
    }
    return hr;
}
static HRESULT WINAPI container(Proxy<Surface> *p, REFIID id, void **out) {
    if (!out)
        return E_POINTER;
    *out = nullptr;
    if (id == iid<Cube> || id == baseTextureId || id == resourceId || !id.Data1) {
        const auto result = parent<Cube>(p, id, out);
        if (result != E_NOINTERFACE && result != D3DERR_NOTFOUND && result != D3DERR_INVALIDCALL)
            return result;
    }
    auto *s = p->inner;
    void *inner = nullptr;
    auto hr = s->lpVtbl->GetContainer(s, __uuidof(Texture), &inner);
    if (SUCCEEDED(hr)) {
        Proxy<Texture> *t = nullptr;
        hr = wrap(hr, static_cast<Texture *>(inner), &t);
        if (SUCCEEDED(hr)) {
            hr = identity(t, id, out);
            release(t);
        }
        return hr;
    }
    D *device = nullptr;
    hr = owner(p, &device);
    if (SUCCEEDED(hr)) {
        hr = identity(device, id, out);
        release(device);
    }
    return hr;
}
#define OBJECT8(T, V)                                                                                        \
    BASE8(T), (void *)owner<T>, PASS8(V, SetPrivateData), PASS8(V, GetPrivateData), PASS8(V, FreePrivateData)
#define RESOURCE8(T, V)                                                                                      \
    OBJECT8(T, V), PASS8(V, SetPriority), PASS8(V, GetPriority), PASS8(V, PreLoad), PASS8(V, GetType)
template <> void *const *methods<Surface>() {
    using V = IDirect3DSurface9Vtbl;
    static void *const table[] = {OBJECT8(Surface, V), (void *)container, (void *)surfaceDesc,
                                  PASS8(V, LockRect), PASS8(V, UnlockRect)};
    static_assert(_countof(table) == 11);
    return table;
}
template <> void *const *methods<Texture>() {
    using V = IDirect3DTexture9Vtbl;
    static void *const table[] = {
        RESOURCE8(Texture, V),   PASS8(V, SetLOD),           PASS8(V, GetLOD),
        PASS8(V, GetLevelCount), (void *)levelDesc<Texture>, (void *)levelSurface,
        PASS8(V, LockRect),      PASS8(V, UnlockRect),       PASS8(V, AddDirtyRect)};
    static_assert(_countof(table) == 19);
    return table;
}
static HRESULT WINAPI face(Proxy<Cube> *t, D3DCUBEMAP_FACES side, UINT level, Proxy<Surface> **out) {
    Surface *s = nullptr;
    auto hr = t->inner->lpVtbl->GetCubeMapSurface(t->inner, side, level, &s);
    return wrap(hr, s, out);
}
struct VolumeDesc {
    D3DFORMAT format;
    D3DRESOURCETYPE type;
    DWORD usage;
    D3DPOOL pool;
    UINT size, width, height, depth;
};
static HRESULT describeVolume(HRESULT hr, const D3DVOLUME_DESC &m, VolumeDesc *out) {
    if (FAILED(hr))
        return hr;
    if (!out)
        return D3DERR_INVALIDCALL;
    *out = {m.Format, m.Type,   m.Usage, m.Pool, m.Width * m.Height * m.Depth * rse_texture::unit(m.Format),
            m.Width,  m.Height, m.Depth};
    return S_OK;
}
static HRESULT WINAPI volumeDesc(Proxy<Volume> *t, UINT l, VolumeDesc *out) {
    D3DVOLUME_DESC m;
    auto hr = t->inner->lpVtbl->GetLevelDesc(t->inner, l, &m);
    return describeVolume(hr, m, out);
}
static HRESULT WINAPI sliceDesc(Proxy<Slice> *s, VolumeDesc *out) {
    D3DVOLUME_DESC m;
    auto hr = s->inner->lpVtbl->GetDesc(s->inner, &m);
    return describeVolume(hr, m, out);
}
static HRESULT WINAPI sliceParent(Proxy<Slice> *s, REFIID id, void **out) {
    if (!out)
        return E_POINTER;
    *out = nullptr;
    return parent<Volume>(s, id, out);
}
static HRESULT WINAPI volumeLevel(Proxy<Volume> *t, UINT l, Proxy<Slice> **out) {
    Slice *s = nullptr;
    auto hr = t->inner->lpVtbl->GetVolumeLevel(t->inner, l, &s);
    return wrap(hr, s, out);
}
template <> void *const *methods<Cube>() {
    using V = IDirect3DCubeTexture9Vtbl;
    static void *const table[] = {RESOURCE8(Cube, V),      PASS8(V, SetLOD),        PASS8(V, GetLOD),
                                  PASS8(V, GetLevelCount), (void *)levelDesc<Cube>, (void *)face,
                                  PASS8(V, LockRect),      PASS8(V, UnlockRect),    PASS8(V, AddDirtyRect)};
    static_assert(_countof(table) == 19);
    return table;
}
template <> void *const *methods<Volume>() {
    using V = IDirect3DVolumeTexture9Vtbl;
    static void *const table[] = {RESOURCE8(Volume, V),    PASS8(V, SetLOD),    PASS8(V, GetLOD),
                                  PASS8(V, GetLevelCount), (void *)volumeDesc,  (void *)volumeLevel,
                                  PASS8(V, LockBox),       PASS8(V, UnlockBox), PASS8(V, AddDirtyBox)};
    static_assert(_countof(table) == 19);
    return table;
}
template <> void *const *methods<Slice>() {
    using V = IDirect3DVolume9Vtbl;
    static void *const table[] = {OBJECT8(Slice, V), (void *)sliceParent, (void *)sliceDesc,
                                  PASS8(V, LockBox), PASS8(V, UnlockBox)};
    static_assert(_countof(table) == 11);
    return table;
}
static HRESULT WINAPI cube(D *d, UINT edge, UINT levels, DWORD usage, D3DFORMAT fmt, D3DPOOL pool,
                           Proxy<Cube> **out) {
    Cube *t = nullptr;
    auto hr = deviceTable.CreateCubeTexture(d->inner, edge, levels, usage, fmt, pool, &t, nullptr);
    return wrap(hr, t, out);
}
static HRESULT WINAPI volume(D *d, UINT w, UINT h, UINT depth, UINT levels, DWORD usage, D3DFORMAT fmt,
                             D3DPOOL pool, Proxy<Volume> **out) {
    Volume *t = nullptr;
    auto hr = deviceTable.CreateVolumeTexture(d->inner, w, h, depth, levels, usage, fmt, pool, &t, nullptr);
    return wrap(hr, t, out);
}
template <class T, class V> static void *const *bufferTable() {
    static void *const table[] = {RESOURCE8(T, V), PASS8(V, Lock), PASS8(V, Unlock), PASS8(V, GetDesc)};
    static_assert(_countof(table) == 14);
    return table;
}
template <> void *const *methods<VB>() { return bufferTable<VB, IDirect3DVertexBuffer9Vtbl>(); }
template <> void *const *methods<IB>() { return bufferTable<IB, IDirect3DIndexBuffer9Vtbl>(); }

static HRESULT WINAPI texture(D *d, UINT w, UINT h, UINT levels, DWORD usage, D3DFORMAT fmt, D3DPOOL pool,
                              Proxy<Texture> **out) {
    Texture *t = nullptr;
    auto hr = deviceTable.CreateTexture(d->inner, w, h, levels, usage, fmt, pool, &t, nullptr);
    return wrap(hr, t, out);
}
static HRESULT WINAPI vertex(D *d, UINT size, DWORD usage, DWORD fvf, D3DPOOL pool, Proxy<VB> **out) {
    VB *v = nullptr;
    auto hr = deviceTable.CreateVertexBuffer(d->inner, size, usage, fvf, pool, &v, nullptr);
    return wrap(hr, v, out);
}
static HRESULT WINAPI indexBuffer(D *d, UINT size, DWORD usage, D3DFORMAT fmt, D3DPOOL pool,
                                  Proxy<IB> **out) {
    IB *v = nullptr;
    auto hr = deviceTable.CreateIndexBuffer(d->inner, size, usage, fmt, pool, &v, nullptr);
    return wrap(hr, v, out);
}
static HRESULT WINAPI renderTarget(D *d, UINT w, UINT h, D3DFORMAT fmt, D3DMULTISAMPLE_TYPE ms, BOOL lockable,
                                   Proxy<Surface> **out) {
    Surface *s = nullptr;
    auto hr = deviceTable.CreateRenderTarget(d->inner, w, h, fmt, ms, 0, lockable, &s, nullptr);
    return wrap(hr, s, out);
}
static HRESULT WINAPI back(D *d, UINT index, D3DBACKBUFFER_TYPE type, Proxy<Surface> **out) {
    Surface *s = nullptr;
    auto hr = deviceTable.GetBackBuffer(d->inner, 0, index, type, &s);
    return wrap(hr, s, out);
}
static HRESULT WINAPI target(D *d, Proxy<Surface> **out) {
    Surface *s = nullptr;
    auto hr = deviceTable.GetRenderTarget(d->inner, 0, &s);
    return wrap(hr, s, out);
}
static HRESULT WINAPI bind(D *d, Proxy<Surface> *s, Proxy<Surface> *depth) {
    Surface *old = nullptr;
    auto hr = deviceTable.GetRenderTarget(d->inner, 0, &old);
    if (FAILED(hr))
        return hr;
    if (s)
        hr = deviceTable.SetRenderTarget(d->inner, 0, s->inner);
    if (SUCCEEDED(hr)) {
        hr = deviceTable.SetDepthStencilSurface(d->inner, depth ? depth->inner : nullptr);
        if (FAILED(hr) && s)
            deviceTable.SetRenderTarget(d->inner, 0, old);
    }
    old->lpVtbl->Release(old);
    return hr;
}
static HRESULT WINAPI imageSurface(D *d, UINT w, UINT h, D3DFORMAT fmt, Proxy<Surface> **out) {
    Surface *obj = nullptr;
    auto hr = deviceTable.CreateOffscreenPlainSurface(d->inner, w, h, fmt, D3DPOOL_SYSTEMMEM, &obj, nullptr);
    return wrap(hr, obj, out);
}
// Копирование ImageSurface в уровень управляемой текстуры D3D8 с разными шагами строк.
static HRESULT copyPixels(Surface *src, Surface *dst, const RECT &from, const RECT &to, unsigned bytes) {
    if (!bytes)
        return D3DERR_NOTAVAILABLE;
    D3DLOCKED_RECT input, output;
    auto hr = src->lpVtbl->LockRect(src, &input, &from, D3DLOCK_READONLY);
    if (FAILED(hr))
        return hr;
    hr = lockCopyTarget(dst, &output, &to);
    if (SUCCEEDED(hr)) {
        // DXT хранит строки блоков 4×4, включая неполный последний блок.
        const LONG block = bytes >= 8 ? 4 : 1;
        const LONG rows = (from.bottom - from.top + block - 1) / block;
        const auto rowBytes = bytes * ((from.right - from.left + block - 1) / block);
        for (LONG y = 0; y < rows; ++y)
            __movsb(static_cast<BYTE *>(output.pBits) + y * output.Pitch,
                    static_cast<const BYTE *>(input.pBits) + y * input.Pitch,
                    rowBytes);
        hr = dst->lpVtbl->UnlockRect(dst);
    }
    auto release = src->lpVtbl->UnlockRect(src);
    return FAILED(hr) ? hr : release;
}
static HRESULT WINAPI copy(D *d, Proxy<Surface> *src, const RECT *rects, UINT count, Proxy<Surface> *dst,
                           const POINT *points) {
    if (!src || !dst || src == dst || (!count && (rects || points)) || (count && !rects))
        return D3DERR_INVALIDCALL;
    D3DSURFACE_DESC a, b;
    if (FAILED(src->inner->lpVtbl->GetDesc(src->inner, &a)) ||
        FAILED(dst->inner->lpVtbl->GetDesc(dst->inner, &b)) || a.Format != b.Format)
        return D3DERR_INVALIDCALL;
    const bool cpuCopy = a.Pool != D3DPOOL_DEFAULT && !(b.Usage & (D3DUSAGE_RENDERTARGET | D3DUSAGE_DEPTHSTENCIL));
    if (!cpuCopy && b.Pool == D3DPOOL_SYSTEMMEM) {
        if (count)
            return D3DERR_INVALIDCALL;
        return deviceTable.GetRenderTargetData(d->inner, src->inner, dst->inner);
    }
    for (UINT i = 0; i < (count ? count : 1); ++i) {
        RECT r = rects ? rects[i] : RECT{0, 0, LONG(a.Width), LONG(a.Height)};
        POINT p = points ? points[i] : POINT{r.left, r.top};
        if (r.left < 0 || r.top < 0 || r.right <= r.left || r.bottom <= r.top || UINT(r.right) > a.Width ||
            UINT(r.bottom) > a.Height || UINT(p.x) >= b.Width || UINT(p.y) >= b.Height ||
            UINT(r.right - r.left) > b.Width - p.x || UINT(r.bottom - r.top) > b.Height - p.y)
            return D3DERR_INVALIDCALL;
        RECT targetArea{p.x, p.y, p.x + (r.right - r.left), p.y + (r.bottom - r.top)};
        HRESULT hr = cpuCopy ? copyPixels(src->inner, dst->inner, r, targetArea, rse_texture::unit(a.Format)) :
            a.Pool == D3DPOOL_SYSTEMMEM
                ? deviceTable.UpdateSurface(d->inner, src->inner, &r, dst->inner, &p)
                : deviceTable.StretchRect(d->inner, src->inner, &r, dst->inner, &targetArea, D3DTEXF_NONE);
        if (FAILED(hr))
            return hr;
    }
    return D3D_OK;
}
static HRESULT WINAPI presentChain(Proxy<Chain> *c, const RECT *a, const RECT *b, HWND w,
                                   const RGNDATA *dirty) {
    return c->inner->lpVtbl->Present(c->inner, a, b, w, dirty, 0);
}
static HRESULT WINAPI chainBuffer(Proxy<Chain> *c, UINT index, D3DBACKBUFFER_TYPE type,
                                  Proxy<Surface> **out) {
    Surface *s = nullptr;
    auto hr = c->inner->lpVtbl->GetBackBuffer(c->inner, index, type, &s);
    return wrap(hr, s, out);
}
template <> void *const *methods<Chain>() {
    static void *const table[] = {BASE8(Chain), (void *)presentChain, (void *)chainBuffer};
    return table;
}
static HRESULT WINAPI newChain(D *d, Present *p, Proxy<Chain> **out) {
    if (!p || !out)
        return D3DERR_INVALIDCALL;
    auto params = p->convert();
    Chain *c = nullptr;
    auto hr = deviceTable.CreateAdditionalSwapChain(d->inner, &params, &c);
    if (SUCCEEDED(hr))
        p->update(params);
    return wrap(hr, c, out);
}
static HRESULT WINAPI createDepth(D *d, UINT w, UINT h, D3DFORMAT f, D3DMULTISAMPLE_TYPE m,
                                  Proxy<Surface> **out) {
    Surface *s = nullptr;
    auto hr = deviceTable.CreateDepthStencilSurface(d->inner, w, h, f, m, 0, FALSE, &s, nullptr);
    return wrap(hr, s, out);
}
static HRESULT WINAPI getDepth(D *d, Proxy<Surface> **out) {
    Surface *s = nullptr;
    auto hr = deviceTable.GetDepthStencilSurface(d->inner, &s);
    return wrap(hr, s, out);
}
static HRESULT WINAPI getFront(D *d, Proxy<Surface> *dst) {
    if (!dst)
        return D3DERR_INVALIDCALL;
    return deviceTable.GetFrontBufferData(d->inner, 0, dst->inner);
}
static HRESULT WINAPI updateTexture(D *d, Proxy<Texture> *src, Proxy<Texture> *dst) {
    if (!src || !dst)
        return D3DERR_INVALIDCALL;
    return deviceTable.UpdateTexture(d->inner, reinterpret_cast<IDirect3DBaseTexture9 *>(src->inner),
                                     reinterpret_cast<IDirect3DBaseTexture9 *>(dst->inner));
}
void initResources(void **slots) {
    slots[29] = (void *)updateTexture;
    slots[26] = (void *)createDepth;
    slots[30] = (void *)getFront;
    slots[33] = (void *)getDepth;
    slots[13] = (void *)newChain;
    slots[16] = (void *)back;
    slots[20] = (void *)texture;
    slots[21] = (void *)volume;
    slots[22] = (void *)cube;
    slots[23] = (void *)vertex;
    slots[24] = (void *)indexBuffer;
    slots[25] = (void *)renderTarget;
    slots[27] = (void *)imageSurface;
    slots[28] = (void *)copy;
    slots[31] = (void *)bind;
    slots[32] = (void *)target;
}
} // namespace legacy8
