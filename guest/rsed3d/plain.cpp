/**
 * Системные поверхности Direct3D 8/9. Изолируют память гостя от указателей
 * HAL. Запись прямоугольника упаковывается в полосы по размеру очереди RGL.
 * Внешняя ссылка на поверхность удерживает устройство даже после Reset.
 */
#include "private_data.hpp"
#include "texture_slots.hpp"

namespace {
using Device = IDirect3DDevice9;
using Surface = IDirect3DSurface9;
IDirect3DSurface9Vtbl methods;
struct Image {
    Surface api;
    ULONG refs;
    D3DSURFACE_DESC desc;
    BYTE *pixels;
    DWORD priority, pitch, unit;
    bool locked;
};
Image *image(Surface *s) { return reinterpret_cast<Image *>(s); }
bool available(Surface *s) { return s && s->lpVtbl == &methods && !image(s)->locked; }
bool inside(const D3DSURFACE_DESC &d, const RECT &r) {
    return r.left >= 0 && r.top >= 0 && r.right > r.left && r.bottom > r.top &&
           unsigned(r.right) <= d.Width && unsigned(r.bottom) <= d.Height;
}
HRESULT WINAPI create(Device *, UINT w, UINT h, D3DFORMAT f, D3DPOOL pool, Surface **out, HANDLE *shared) {
    if (!out)
        return D3DERR_INVALIDCALL;
    *out = nullptr;
    const auto unit = rse_texture::unit(f);
    if (!w || !h || w > 2048 || h > 1536 || shared || pool != D3DPOOL_SYSTEMMEM ||
        (unit != 1 && unit != 2 && unit != 4))
        return D3DERR_INVALIDCALL;
    const UINT pitch = (w * unit + 3) & ~3u;
    const UINT bytes = pitch * h;
    if (resourceBytes > (64u << 20) - bytes)
        return D3DERR_OUTOFVIDEOMEMORY;
    auto *obj = static_cast<Image *>(HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(Image) + bytes));
    if (!obj)
        return E_OUTOFMEMORY;
    obj->api.lpVtbl = &methods;
    obj->refs = 1;
    obj->pitch = pitch;
    obj->unit = unit;
    obj->desc = {f, D3DRTYPE_SURFACE, 0, pool, D3DMULTISAMPLE_NONE, 0, w, h};
    obj->pixels = reinterpret_cast<BYTE *>(obj + 1);
    *out = &obj->api;
    resourceBytes += bytes;
    retainDevice();
    return S_OK;
}
HRESULT WINAPI download(Device *, Surface *src, Surface *dst) {
    unsigned id;
    D3DSURFACE_DESC d;
    if (!available(dst) || !getOutput(src, id, d) || d.MultiSampleType)
        return D3DERR_INVALIDCALL;
    auto &m = image(dst)->desc;
    if (m.Width != d.Width || m.Height != d.Height || m.Format != d.Format)
        return D3DERR_INVALIDCALL;
    auto *data = image(dst)->pixels;
    if (id)
        return readState(RD_TARGET_ROWS, id, 0, data, d.Width * d.Height * 4);
    const unsigned limit = (RGL_WORDS - 11) / d.Width;
    for (unsigned y = 0; y < d.Height; y += limit) {
        const unsigned rows = d.Height - y < limit ? d.Height - y : limit;
        auto hr = readState(RD_BACK_ROWS, y, rows, data + 4 * y * d.Width, 4 * rows * d.Width);
        if (FAILED(hr))
            return hr;
    }
    return D3D_OK;
}
HRESULT WINAPI upload(Device *, Surface *src, const RECT *area, Surface *dst, const POINT *offset) {
    unsigned id;
    D3DSURFACE_DESC d;
    if (!available(src) || !getOutput(dst, id, d) || d.MultiSampleType)
        return D3DERR_INVALIDCALL;
    auto &m = image(src)->desc;
    RECT r = area ? *area : RECT{0, 0, LONG(m.Width), LONG(m.Height)};
    if (d.Format != m.Format || !inside(m, r))
        return D3DERR_INVALIDCALL;
    const unsigned x = offset ? offset->x : 0, y = offset ? offset->y : 0;
    const unsigned w = r.right - r.left, h = r.bottom - r.top;
    if (x >= d.Width || y >= d.Height || w > d.Width - x || h > d.Height - y)
        return D3DERR_INVALIDCALL;
    const unsigned limit = (RGL_WORDS - 12) / w;
    BYTE *packed = nullptr;
    if (w != m.Width) {
        packed = static_cast<BYTE *>(HeapAlloc(GetProcessHeap(), 0, 4 * w * (h < limit ? h : limit)));
        if (!packed)
            return E_OUTOFMEMORY;
    }
    HRESULT hr = D3D_OK;
    for (unsigned row = 0; row < h; row += limit) {
        unsigned count = h - row < limit ? h - row : limit;
        auto *pixels = image(src)->pixels + 4 * ((r.top + row) * m.Width + r.left);
        if (packed)
            for (unsigned i = 0; i < count; ++i)
                __movsb(packed + i * w * 4, pixels + i * m.Width * 4, w * 4);
        const unsigned args[] = {RD_TARGET_ROWS, id, x, y + row, x + w, y + row + count};
        hr = submit(args, 6, packed ? packed : pixels, count * w * 4);
        if (FAILED(hr))
            break;
    }
    if (packed)
        HeapFree(GetProcessHeap(), 0, packed);
    return hr;
}
} // namespace
void initPlainSurfaces() {
    deviceTable.CreateOffscreenPlainSurface = create;
    deviceTable.GetFrontBufferData = [](Device *, UINT chain, Surface *dst) {
        if (chain || !available(dst) || image(dst)->unit != 4)
            return D3DERR_INVALIDCALL;
        auto *obj = image(dst);
        const auto w = obj->desc.Width, h = obj->desc.Height;
        const unsigned limit = (RGL_WORDS - 11) / w;
        for (unsigned y = 0; y < h; y += limit) {
            auto rows = h - y < limit ? h - y : limit;
            auto hr = readState(RD_FRONT_ROWS, y, rows, obj->pixels + y * w * 4, rows * w * 4);
            if (FAILED(hr))
                return hr;
        }
        return D3D_OK;
    };
    deviceTable.GetRenderTargetData = download;
    deviceTable.UpdateSurface = upload;
    methods.QueryInterface = [](Surface *s, REFIID id, void **out) {
        if (id == __uuidof(IDirect3DResource9))
            return query(s, __uuidof(Surface), out);
        return query(s, id, out);
    };
    methods.AddRef = [](Surface *s) { return ++image(s)->refs; };
    methods.Release = [](Surface *s) {
        auto *obj = image(s);
        if (--obj->refs)
            return obj->refs;
        metadata::clear(s);
        resourceBytes -= obj->pitch * obj->desc.Height;
        HeapFree(GetProcessHeap(), 0, obj);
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
        *out = image(s)->desc;
        return S_OK;
    };
    methods.LockRect = [](Surface *s, D3DLOCKED_RECT *out, const RECT *area, DWORD flags) {
        auto *obj = image(s);
        if (!out || obj->locked || (flags & (D3DLOCK_DISCARD | D3DLOCK_NOOVERWRITE)) ||
            (area && !inside(obj->desc, *area)))
            return D3DERR_INVALIDCALL;
        out->Pitch = obj->pitch;
        out->pBits = obj->pixels + (area ? area->top * out->Pitch + area->left * obj->unit : 0);
        obj->locked = true;
        return D3D_OK;
    };
    methods.UnlockRect = [](Surface *s) {
        if (!image(s)->locked)
            return D3DERR_INVALIDCALL;
        image(s)->locked = false;
        return D3D_OK;
    };
    methods.GetType = [](Surface *) { return D3DRTYPE_SURFACE; };
    methods.GetContainer = [](Surface *, REFIID id, void **out) {
        auto *d = retainDevice();
        auto hr = deviceTable.QueryInterface(d, id, out);
        releaseDevice();
        return hr;
    };
    methods.SetPriority = [](Surface *s, DWORD value) {
        auto old = image(s)->priority;
        image(s)->priority = value;
        return old;
    };
    methods.GetPriority = [](Surface *s) { return image(s)->priority; };
    methods.PreLoad = [](Surface *) {}; // Системная память уже доступна процессу.
    methods.GetDC = [](Surface *, HDC *) { return D3DERR_NOTAVAILABLE; };
    methods.ReleaseDC = [](Surface *, HDC) { return D3DERR_INVALIDCALL; };
    metadata::connect<Surface>(methods);
}
