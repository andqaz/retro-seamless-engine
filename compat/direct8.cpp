/**
 * Локальный клиент Direct3D 8 для Windows 11. Сохраняет системную отрисовку
 * и формат поверхностей. Добавляет контроль ритма Present для одного HAL.
 */
#define CINTERFACE
#include "frame_clock.hpp"
#define WINBOOL BOOL
#define __MSABI_LONG(value) value##L
#pragma warning(push)
#pragma warning(disable:4201)
#include <d3d8.h>
#pragma warning(pop)
#include "capture8.hpp"
#include "filter.hpp"
#include <algorithm>
#include "enhance/d3d8.hpp"
#include "enhance/material8.hpp"
#pragma comment(linker,"/export:Direct3DCreate8=_create8@4")
namespace {
IDirect3D8Vtbl api{};
IDirect3DDevice8Vtbl device{};
// Оригинальная таблица драйвера может содержать дополнительные приватные
// методы. Возвращаем приложению отдельный интерфейс с публичным ABI SDK.
template<class T> struct Forward {
    T view{};
    T *real{};
};
Forward<IDirect3D8> factoryView;
Forward<IDirect3DDevice8> deviceView;

template<auto member, class Table, class T, class Result, class... Args>
Result (WINAPI *forward(Result (WINAPI *Table::*)(T *,Args...)))(T *,Args...) {
    return [](T *self, Args... args) -> Result {
        auto *d = reinterpret_cast<Forward<T> *>(self)->real;
        return (d->lpVtbl->*member)(d,args...);
    };
}
#define RSE_METHOD(table,name) target.name = forward<&table::name>(&table::name);
void prepareDevice(IDirect3DDevice8Vtbl &target) {
#include "IDirect3DDevice8.inc"
}
void prepareApi(IDirect3D8Vtbl &target) {
#include "IDirect3D8.inc"
}
#undef RSE_METHOD

unsigned maxFilter{};
bool mipLinear{};
HRESULT WINAPI textureState(IDirect3DDevice8 *view,DWORD stage,D3DTEXTURESTAGESTATETYPE key,DWORD value) {
    auto *d=reinterpret_cast<Forward<IDirect3DDevice8>*>(view)->real;
    auto set=d->lpVtbl->SetTextureStageState;
    if(key==D3DTSS_MIPFILTER && value==D3DTEXF_POINT && mipLinear)
        return set(d,stage,key,D3DTEXF_LINEAR);
    if(maxFilter>1 && key==D3DTSS_MINFILTER && value==D3DTEXF_LINEAR) {
        if(SUCCEEDED(set(d,stage,D3DTSS_MAXANISOTROPY,maxFilter)) &&
           SUCCEEDED(set(d,stage,key,D3DTEXF_ANISOTROPIC))) return S_OK;
    }
    return set(d,stage,key,value);
}

rse::enhance::Pass8 enhancement;
rse::material::Cache8 materials;
HRESULT WINAPI bindTexture(IDirect3DDevice8*,DWORD stage,IDirect3DBaseTexture8* b){
    auto d=deviceView.real;
    return d->lpVtbl->SetTexture(d,stage,stage==0?materials.select(b):b);
}
HRESULT WINAPI queryTexture(IDirect3DDevice8*,DWORD stage,IDirect3DBaseTexture8** b){
    auto d=deviceView.real;
    auto hr=d->lpVtbl->GetTexture(d,stage,b);
    if(SUCCEEDED(hr) && b)materials.original(*b);
    return hr;
}
HRESULT WINAPI resetDevice(IDirect3DDevice8*, D3DPRESENT_PARAMETERS* pp) {
    auto d=deviceView.real;
    materials.clear();
    enhancement.clear(d);
    const auto hr=d->lpVtbl->Reset(d,pp);
    if(SUCCEEDED(hr))rse::enhance::attachDepth8(d,pp);
    return hr;
}
ULONG WINAPI releaseDevice(IDirect3DDevice8*) {
    auto d=deviceView.real;
    materials.clear();
    enhancement.clear(d);
    return d->lpVtbl->Release(d);
}

HRESULT WINAPI present(IDirect3DDevice8 *d, const RECT *src, const RECT *dst, HWND window, const RGNDATA *dirty) {
    auto *real = reinterpret_cast<Forward<IDirect3DDevice8> *>(d)->real;
    materials.poll(real);
    const bool capture=capture8::requested();
    if(capture && rse::enhance::depthLightingEnabled())capture8::frame(real,"rse-before.bmp");
    HRESULT hr=S_FALSE;
    if(rse::enhance::depthLightingEnabled()) {
        rse::enhance::DepthRead8 z(real);
        if(z.detached)hr=enhancement.process(real,rse::enhance::settings(),z.texture);
    } else hr=enhancement.process(real,rse::enhance::settings());
    static HRESULT previous=S_FALSE;
    if(previous!=hr) {
        rse::mode("Enhance8",0,0,hr);
        previous=hr;
    }
    rse::clock().wait();
    if(capture)capture8::frame(real,"rse-frame.bmp");
    const auto result = real->lpVtbl->Present(real,src,dst,window,dirty);
    if (SUCCEEDED(result)) rse::clock().finish();
    return result;
}

HRESULT WINAPI createDevice(IDirect3D8 *a, UINT adapter, D3DDEVTYPE type, HWND focus, DWORD flags,
                            D3DPRESENT_PARAMETERS *pp, IDirect3DDevice8 **out) {
    auto *real = reinterpret_cast<Forward<IDirect3D8> *>(a)->real;
    const auto result = real->lpVtbl->CreateDevice(real,adapter,type,focus,flags,pp,out);
    if (pp) rse::mode("D3D8",pp->BackBufferWidth,pp->BackBufferHeight,result);
    if (SUCCEEDED(result) && out && *out) {
        if (pp && pp->Windowed) {
            HWND wnd = pp->hDeviceWindow ? pp->hDeviceWindow : focus;
            const int x=(GetSystemMetrics(SM_CXSCREEN)-int(pp->BackBufferWidth))/2;
            const int y=(GetSystemMetrics(SM_CYSCREEN)-int(pp->BackBufferHeight))/2;
            if (wnd && IsWindowVisible(wnd) && pp->BackBufferWidth && pp->BackBufferHeight && x>=0 && y>=0) {
                SetWindowLongW(wnd,GWL_STYLE,WS_POPUP|WS_VISIBLE);
                SetWindowPos(wnd,HWND_TOP,x,y,pp->BackBufferWidth,pp->BackBufferHeight,SWP_FRAMECHANGED);
            }
        }
        if(rse::enhance::depthLightingEnabled())
            rse::mode("Depth8",pp?pp->BackBufferWidth:0,pp?pp->BackBufferHeight:0,
                      rse::enhance::attachDepth8(*out,pp));
        prepareDevice(device);
        device.Present = present;
        if(rse::enhance::textureCache()){
            device.SetTexture=bindTexture;
            device.GetTexture=queryTexture;
        }
        device.Reset = resetDevice;
        device.Release = releaseDevice;
        D3DCAPS8 caps{};
        if((rse::anisotropy() || rse::smoothMips()) && SUCCEEDED((*out)->lpVtbl->GetDeviceCaps(*out,&caps))) {
            maxFilter=(caps.TextureFilterCaps&D3DPTFILTERCAPS_MINFANISOTROPIC)?
                (std::min)(rse::anisotropy(),unsigned(caps.MaxAnisotropy)):0;
            mipLinear=rse::smoothMips() && (caps.TextureFilterCaps&D3DPTFILTERCAPS_MIPFLINEAR);
            device.SetTextureStageState=textureState;
        }
        deviceView.real = *out;
        deviceView.view.lpVtbl = &device;
        *out = &deviceView.view;
    }
    return result;
}
}
/// Возвращает системный объект D3D8 с локальной таблицей вызовов.
extern "C" IDirect3D8 *WINAPI create8(UINT sdk) {
    static const auto library = rse::systemModule(L"d3d8.dll");
    static auto factory = reinterpret_cast<decltype(&create8)>(GetProcAddress(library,"Direct3DCreate8"));
    if (!factory || factory == create8) return nullptr;
    auto *a = factory(sdk);
    if (!a) return nullptr;
    prepareApi(api);
    api.CreateDevice = createDevice;
    factoryView.real = a;
    factoryView.view.lpVtbl = &api;
    return &factoryView.view;
}
