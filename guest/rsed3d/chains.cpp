/**
 * Цепочки вывода Direct3D 9. Основная цепочка получает обратный буфер устройства,
 * дополнительные владеют отдельными целями HAL в общем бюджете видеопамяти.
 * Каждый Present публикует целый кадр на единственном виртуальном мониторе.
 */
#include "texture_slots.hpp"
namespace {
using Device = IDirect3DDevice9;
using Chain = IDirect3DSwapChain9;
using Surface = IDirect3DSurface9;
struct Output {
    Chain api;
    ULONG refs;
    D3DPRESENT_PARAMETERS parameters;
    Surface *target;
};
IDirect3DSwapChain9Vtbl methods;
Output primary;
Output *output(Chain *p) { return reinterpret_cast<Output *>(p); }
ULONG WINAPI retain(Chain *p) {
    auto *obj = output(p);
    if (!obj->refs)
        retainDevice();
    return ++obj->refs;
}
ULONG WINAPI release(Chain *p) {
    auto *obj = output(p);
    if (--obj->refs)
        return obj->refs;
    if (obj != &primary) {
        obj->target->lpVtbl->Release(obj->target);
        HeapFree(GetProcessHeap(), 0, obj);
    }
    releaseDevice();
    return 0;
}
HRESULT WINAPI create(Device *d, D3DPRESENT_PARAMETERS *p, Chain **out) {
    if (!out)
        return D3DERR_INVALIDCALL;
    *out = nullptr;
    if (!p || !p->Windowed || !primary.parameters.Windowed || p->MultiSampleType || p->MultiSampleQuality ||
        p->BackBufferCount > 1 || p->Flags || p->EnableAutoDepthStencil ||
        (p->SwapEffect != D3DSWAPEFFECT_COPY && p->SwapEffect != D3DSWAPEFFECT_DISCARD))
        return D3DERR_INVALIDCALL;
    auto next = *p;
    if (!next.BackBufferWidth || !next.BackBufferHeight) {
        RECT r{};
        if (!next.hDeviceWindow || !GetClientRect(next.hDeviceWindow, &r))
            return D3DERR_INVALIDCALL;
        if (!next.BackBufferWidth)
            next.BackBufferWidth = r.right;
        if (!next.BackBufferHeight)
            next.BackBufferHeight = r.bottom;
    }
    if (next.BackBufferFormat == D3DFMT_UNKNOWN)
        next.BackBufferFormat = primary.parameters.BackBufferFormat;
    next.BackBufferCount = 1;
    auto *obj = static_cast<Output *>(HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(Output)));
    if (!obj)
        return E_OUTOFMEMORY;
    auto hr =
        deviceTable.CreateRenderTarget(d, next.BackBufferWidth, next.BackBufferHeight, next.BackBufferFormat,
                                       D3DMULTISAMPLE_NONE, 0, FALSE, &obj->target, nullptr);
    if (FAILED(hr)) {
        HeapFree(GetProcessHeap(), 0, obj);
        return hr;
    }
    obj->api.lpVtbl = &methods;
    obj->parameters = next;
    *p = next;
    *out = &obj->api;
    retain(*out);
    return D3D_OK;
}
HRESULT WINAPI present(Chain *p, const RECT *from, const RECT *to, HWND wnd, const RGNDATA *dirty,
                       DWORD flags) {
    auto *obj = output(p);
    if (inScene() || from || to || dirty || flags || (wnd && wnd != obj->parameters.hDeviceWindow))
        return D3DERR_INVALIDCALL;
    if (!obj->target)
        return deviceTable.Present(nullptr, nullptr, nullptr, nullptr, nullptr);
    D3DSURFACE_DESC desc;
    unsigned id;
    if (!getOutput(obj->target, id, desc))
        return D3DERR_INVALIDCALL;
    return command(RD_PRESENT_TARGET, id);
}
} // namespace
bool primaryHeld() { return primary.refs != 0; }
void setPrimaryChain(const D3DPRESENT_PARAMETERS &p) { primary.parameters = p; }
void initChains() {
    primary.api.lpVtbl = &methods;
    methods.QueryInterface = [](Chain *p, REFIID id, void **out) { return query(p, id, out); };
    methods.AddRef = retain;
    methods.Release = release;
    methods.Present = present;
    methods.GetDevice = [](Chain *, Device **out) {
        if (!out)
            return D3DERR_INVALIDCALL;
        *out = retainDevice();
        return D3D_OK;
    };
    methods.GetBackBuffer = [](Chain *p, UINT index, D3DBACKBUFFER_TYPE type, Surface **out) {
        if (!out || type != D3DBACKBUFFER_TYPE_MONO)
            return D3DERR_INVALIDCALL;
        auto *obj = output(p);
        if (!obj->target)
            return deviceTable.GetBackBuffer(nullptr, 0, index, type, out);
        if (index)
            return D3DERR_INVALIDCALL;
        *out = obj->target;
        (*out)->lpVtbl->AddRef(*out);
        return D3D_OK;
    };
    methods.GetPresentParameters = [](Chain *p, D3DPRESENT_PARAMETERS *out) {
        if (!out)
            return D3DERR_INVALIDCALL;
        *out = output(p)->parameters;
        return D3D_OK;
    };
    methods.GetDisplayMode = [](Chain *, D3DDISPLAYMODE *out) {
        return deviceTable.GetDisplayMode(nullptr, 0, out);
    };
    methods.GetRasterStatus = [](Chain *, D3DRASTER_STATUS *out) {
        return deviceTable.GetRasterStatus(nullptr, 0, out);
    };
    methods.GetFrontBufferData = [](Chain *, Surface *dst) {
        return deviceTable.GetFrontBufferData(nullptr, 0, dst);
    };
    deviceTable.CreateAdditionalSwapChain = create;
    deviceTable.GetSwapChain = [](Device *, UINT index, Chain **out) {
        if (!out || index)
            return D3DERR_INVALIDCALL;
        *out = &primary.api;
        retain(*out);
        return D3D_OK;
    };
}