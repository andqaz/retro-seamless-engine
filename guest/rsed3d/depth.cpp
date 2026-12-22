/**
 * Управление IDirect3DSurface9 с назначением DEPTHSTENCIL.
 * Привязка к устройству переживает Release приложения без циклической
 * ссылки. Нулевая поверхность принадлежит цепочке вывода устройства.
 */
#include "private_data.hpp"
#include "client.hpp"
namespace {
using Device = IDirect3DDevice9;
using Surface = IDirect3DSurface9;
struct Depth {
    Surface api;
    ULONG refs;
    D3DSURFACE_DESC desc;
    unsigned bytes;
    DWORD priority;
};
Depth slots[depthSlots];
Depth *active = slots;
IDirect3DSurface9Vtbl methods;
Depth *view(Surface *s) { return reinterpret_cast<Depth *>(s); }
void collect(Depth *z) {
    if (!z || z == slots || z == active || z->refs || !z->bytes)
        return;
    command(RD_DEPTH_FREE, unsigned(z - slots));
    resourceBytes -= z->bytes;
    z->bytes = 0;
}
ULONG WINAPI retain(Surface *s) {
    auto *z = view(s);
    if (!z->refs)
        retainDevice();
    return ++z->refs;
}
HRESULT WINAPI bind(Device *, Surface *s) {
    if (s && (s->lpVtbl != &methods || !view(s)->refs))
        return D3DERR_INVALIDCALL;
    auto *next = view(s);
    if (next == active)
        return D3D_OK;
    auto hr = command(RD_DEPTH_SET, next ? unsigned(next - slots) : noDepth);
    if (SUCCEEDED(hr)) {
        auto *previous = active;
        active = next;
        collect(previous);
    }
    return hr;
}
HRESULT WINAPI create(Device *, UINT w, UINT h, D3DFORMAT fmt, D3DMULTISAMPLE_TYPE samples, DWORD quality,
                      BOOL discard, Surface **out, HANDLE *shared) {
    if (!out)
        return D3DERR_INVALIDCALL;
    *out = nullptr;
    if (!w || !h || w > 2048 || h > 1536 || quality || shared || !validSamples(samples) ||
        (fmt != D3DFMT_D16 && fmt != D3DFMT_D24S8))
        return D3DERR_INVALIDCALL;
    const unsigned bytes = w * h * (fmt == D3DFMT_D16 ? 2 : 4) * (samples ? unsigned(samples) : 1);
    if (bytes > (64u << 20) - resourceBytes)
        return D3DERR_OUTOFVIDEOMEMORY;
    for (unsigned i = 1; i < depthSlots; ++i) {
        auto &z = slots[i];
        if (z.bytes)
            continue;
        auto hr = command(RD_DEPTH_CREATE, i, w, h, fmt, samples, discard != 0);
        if (FAILED(hr))
            return hr;
        z.api.lpVtbl = &methods;
        z.desc = {fmt, D3DRTYPE_SURFACE, D3DUSAGE_DEPTHSTENCIL, D3DPOOL_DEFAULT, samples, 0, w, h};
        z.priority = 0;
        z.bytes = bytes;
        resourceBytes += bytes;
        *out = &z.api;
        retain(*out);
        return D3D_OK;
    }
    return D3DERR_OUTOFVIDEOMEMORY;
}
} // namespace
bool depthHeld() {
    for (auto &z : slots)
        if (z.refs)
            return true;
    return false;
}
HRESULT restoreDepth() {
    if (active == slots)
        return S_OK;
    auto hr = command(RD_DEPTH_SET, 0);
    if (SUCCEEDED(hr)) {
        auto *old = active;
        active = slots;
        collect(old);
    }
    return hr;
}
void describeDepth(UINT width, UINT height, D3DMULTISAMPLE_TYPE samples) {
    slots[0].api.lpVtbl = &methods;
    slots[0].desc = {
        D3DFMT_D24S8, D3DRTYPE_SURFACE, D3DUSAGE_DEPTHSTENCIL, D3DPOOL_DEFAULT, samples, 0, width, height};
}
void initDepth() {
    deviceTable.CreateDepthStencilSurface = create;
    deviceTable.SetDepthStencilSurface = bind;
    deviceTable.GetDepthStencilSurface = [](Device *, Surface **out) {
        if (!out)
            return D3DERR_INVALIDCALL;
        *out = active ? &active->api : nullptr;
        if (!active)
            return D3DERR_NOTFOUND;
        retain(*out);
        return S_OK;
    };
    methods.QueryInterface = [](Surface *s, REFIID id, void **out) {
        if (id == __uuidof(IDirect3DResource9))
            return query(s, __uuidof(Surface), out);
        return query(s, id, out);
    };
    methods.AddRef = retain;
    methods.Release = [](Surface *s) {
        auto *z = view(s);
        if (--z->refs)
            return z->refs;
        metadata::clear(s);
        collect(z);
        releaseDevice();
        return 0ul;
    };
    methods.GetDevice = [](Surface *, Device **out) {
        if (!out)
            return D3DERR_INVALIDCALL;
        *out = retainDevice();
        return S_OK;
    };
    methods.GetDesc = [](Surface *s, D3DSURFACE_DESC *out) {
        if (!out)
            return D3DERR_INVALIDCALL;
        *out = view(s)->desc;
        return S_OK;
    };
    methods.GetContainer = [](Surface *, REFIID id, void **out) {
        auto *d = retainDevice();
        auto hr = deviceTable.QueryInterface(d, id, out);
        releaseDevice();
        return hr;
    };
    methods.GetType = [](Surface *) { return D3DRTYPE_SURFACE; };
    methods.SetPriority = [](Surface *s, DWORD value) {
        auto old = view(s)->priority;
        view(s)->priority = value;
        return old;
    };
    methods.GetPriority = [](Surface *s) { return view(s)->priority; };
    methods.PreLoad = [](Surface *) {}; // Буфер уже создан в памяти HAL.
    methods.LockRect = [](Surface *, D3DLOCKED_RECT *, const RECT *, DWORD) { return D3DERR_INVALIDCALL; };
    methods.UnlockRect = [](Surface *) { return D3DERR_INVALIDCALL; };
    methods.GetDC = [](Surface *, HDC *) { return D3DERR_INVALIDCALL; };
    methods.ReleaseDC = [](Surface *, HDC) { return D3DERR_INVALIDCALL; };
    metadata::connect<Surface>(methods);
}