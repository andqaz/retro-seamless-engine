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
#include "enhance/scene_light.hpp"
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

HRESULT WINAPI sceneLight8(IDirect3DDevice8*,DWORD index,const D3DLIGHT8* source){
    if(!source)return D3DERR_INVALIDCALL;
    auto lit=rse::scene::illuminate(*source);
    auto* real=deviceView.real;
    return real->lpVtbl->SetLight(real,index,&lit);
}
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

/// Zero Hour переиспользует глубину между кадрами при замене штатной поверхности.
/// Сбрасываем только собственный INTZ после показа, не затрагивая цвет и цели игры.
static void resetZeroDepth(IDirect3DDevice8* d) {
    static const bool zero=[] {
        wchar_t path[MAX_PATH]{};
        const DWORD length=GetModuleFileNameW(nullptr,path,MAX_PATH);
        if(!length || length>=MAX_PATH)return false;
        auto name=wcsrchr(path,L'\\');
        return name && !_wcsicmp(name+1,L"generalszh.exe");
    }();
    if(!zero)return;
    auto v=d->lpVtbl;
    IDirect3DSurface8* surface{};
    if(FAILED(v->GetDepthStencilSurface(d,&surface)) || !surface)return;
    D3DSURFACE_DESC desc{};
    const auto hr=surface->lpVtbl->GetDesc(surface,&desc);
    surface->lpVtbl->Release(surface);
    if(FAILED(hr) || desc.Format!=rse::enhance::depthFormat8)return;
    D3DVIEWPORT8 saved{};
    if(FAILED(v->GetViewport(d,&saved)))return;
    D3DVIEWPORT8 full{0,0,desc.Width,desc.Height,0,1};
    if(FAILED(v->SetViewport(d,&full)))return;
    const auto result=v->Clear(d,0,nullptr,D3DCLEAR_ZBUFFER|D3DCLEAR_STENCIL,0,1.f,0);
    const auto restored=v->SetViewport(d,&saved);
    static HRESULT last=S_FALSE;
    const auto status=FAILED(restored)?restored:result;
    if(status!=last) {
        rse::mode("ZeroDepthReset",desc.Width,desc.Height,status);
        last=status;
    }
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
    if (SUCCEEDED(result)) {
        if(rse::enhance::depthLightingEnabled())resetZeroDepth(real);
        rse::clock().finish();
    }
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
        if(rse::scene::light>0)device.SetLight=sceneLight8;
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
