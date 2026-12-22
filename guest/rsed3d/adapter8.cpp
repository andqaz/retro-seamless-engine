/**
 * Фабрика Direct3D 8. Переводит параметры экрана, идентификатор адаптера
 * и возможности устройства в структуры SDK 8 без подмены системных библиотек.
 */
#include "legacy8.hpp"

namespace legacy8 {
using A = Proxy<Api>;
using V = IDirect3D9Vtbl;
HRESULT caps(UINT adapter, D3DDEVTYPE type, void *out) {
    if (!out)
        return D3DERR_INVALIDCALL;
    D3DCAPS9 c;
    HRESULT hr = getCaps(nullptr, adapter, type, &c);
    if (SUCCEEDED(hr)) {
        c.VertexShaderVersion = D3DVS_VERSION(1, 1);
        c.PixelShaderVersion = D3DPS_VERSION(1, 1);
        c.MaxVertexShaderConst = 96;
        constexpr DWORD rasterZBias8 = 0x4000;
        c.RasterCaps |= rasterZBias8;
        constexpr unsigned bytes = offsetof(D3DCAPS9, PixelShader1xMaxValue) + 4;
        static_assert(bytes == 212);
        __movsb(static_cast<BYTE *>(out), reinterpret_cast<BYTE *>(&c), bytes);
    }
    return hr;
}
static HRESULT WINAPI identifier(A *a, UINT i, DWORD flags, BYTE *out) {
    if (!out)
        return D3DERR_INVALIDCALL;
    D3DADAPTER_IDENTIFIER9 id;
    HRESULT hr = apiTable.GetAdapterIdentifier(a->inner, i, flags, &id);
    if (SUCCEEDED(hr)) {
        __movsb(out, reinterpret_cast<BYTE *>(&id), 1024);
        __movsb(out + 1024, reinterpret_cast<BYTE *>(&id.DriverVersion), 44);
    }
    return hr;
}
static UINT WINAPI count(A *a, UINT i) { return apiTable.GetAdapterModeCount(a->inner, i, D3DFMT_X8R8G8B8); }
static HRESULT WINAPI mode(A *a, UINT i, UINT n, D3DDISPLAYMODE *out) {
    return apiTable.EnumAdapterModes(a->inner, i, D3DFMT_X8R8G8B8, n, out);
}
static HRESULT WINAPI samples(A *a, UINT i, D3DDEVTYPE type, D3DFORMAT fmt, BOOL win,
                              D3DMULTISAMPLE_TYPE ms) {
    return apiTable.CheckDeviceMultiSampleType(a->inner, i, type, fmt, win, ms, nullptr);
}
static HRESULT WINAPI get(A *, UINT i, D3DDEVTYPE type, void *out) { return caps(i, type, out); }
static HRESULT WINAPI create(A *a, UINT i, D3DDEVTYPE type, HWND window, DWORD flags, Present *p, D **out) {
    if (!p || !out)
        return D3DERR_INVALIDCALL;
    Device *d = nullptr;
    auto params = p->convert();
    HRESULT hr = apiTable.CreateDevice(a->inner, i, type, window, flags, &params, &d);
    if (SUCCEEDED(hr)) {
        p->update(params);
        resetBase();
    }
    return wrap(hr, d, out);
}
template <> void *const *methods<Api>() {
    static void *const table[] = {BASE8(Api),
                                  PASS8(V, RegisterSoftwareDevice),
                                  PASS8(V, GetAdapterCount),
                                  (void *)identifier,
                                  (void *)count,
                                  (void *)mode,
                                  PASS8(V, GetAdapterDisplayMode),
                                  PASS8(V, CheckDeviceType),
                                  PASS8(V, CheckDeviceFormat),
                                  (void *)samples,
                                  PASS8(V, CheckDepthStencilMatch),
                                  (void *)get,
                                  PASS8(V, GetAdapterMonitor),
                                  (void *)create};
    static_assert(_countof(table) == 16);
    return table;
}
} // namespace legacy8

/// Создаёт интерфейс SDK 8.0 или 8.1 при наличии аппаратной очереди RSE.
extern "C" legacy8::Proxy<legacy8::Api> *WINAPI Direct3DCreate8(UINT version) {
    if (version != 120 && version != 220)
        return nullptr;
    legacy8::Proxy<legacy8::Api> *out = nullptr;
    legacy8::wrap(S_OK, Direct3DCreate9(D3D_SDK_VERSION), &out);
    return out;
}
