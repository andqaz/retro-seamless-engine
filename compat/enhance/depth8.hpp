/**
 * Читаемый Z для Direct3D 8. Сохраняет размер, разрядность и stencil D24S8.
 * Устройство владеет поверхностью. Во время выборки снимаем привязку Z,
 * после прохода восстанавливаем исходные цель и viewport.
 */
#pragma once
#include "settings.hpp"

namespace rse::enhance {
inline constexpr D3DFORMAT depthFormat8=D3DFORMAT(MAKEFOURCC('I','N','T','Z'));

/// Подменяет только поддерживаемый автоматический Z до первого кадра.
/// На драйверах без INTZ оставляет штатную поверхность игры.
inline HRESULT attachDepth8(IDirect3DDevice8* d,const D3DPRESENT_PARAMETERS* pp) {
    if(!depthLightingEnabled() || !pp || !pp->EnableAutoDepthStencil ||
       pp->AutoDepthStencilFormat!=D3DFMT_D24S8 || pp->MultiSampleType!=D3DMULTISAMPLE_NONE)return S_FALSE;
    IDirect3DSurface8 *color{},*depth{};
    IDirect3DTexture8* texture{};
    D3DSURFACE_DESC desc{};
    auto v=d->lpVtbl;
    auto hr=v->GetRenderTarget(d,&color);
    if(SUCCEEDED(hr))hr=color->lpVtbl->GetDesc(color,&desc);
    if(SUCCEEDED(hr))hr=v->CreateTexture(d,desc.Width,desc.Height,1,D3DUSAGE_DEPTHSTENCIL,
                                         depthFormat8,D3DPOOL_DEFAULT,&texture);
    if(SUCCEEDED(hr))hr=texture->lpVtbl->GetSurfaceLevel(texture,0,&depth);
    if(SUCCEEDED(hr))hr=v->SetRenderTarget(d,color,depth);
    if(depth)depth->lpVtbl->Release(depth);
    if(texture)texture->lpVtbl->Release(texture);
    if(color)color->lpVtbl->Release(color);
    return hr;
}

/// Ограничивает чтение глубины одним вызовом обработки, в том числе при ошибке шейдера.
struct DepthRead8 {
    IDirect3DDevice8* device;
    IDirect3DSurface8 *color{},*depth{};
    IDirect3DTexture8* texture{};
    D3DVIEWPORT8 viewport{};
    bool detached{};
    explicit DepthRead8(IDirect3DDevice8* d):device(d) {
        auto v=d->lpVtbl;
        D3DSURFACE_DESC desc{};
        if(FAILED(v->GetDepthStencilSurface(d,&depth)) || !depth ||
           FAILED(depth->lpVtbl->GetDesc(depth,&desc)) || desc.Format!=depthFormat8 ||
           FAILED(depth->lpVtbl->GetContainer(depth,IID_IDirect3DTexture8,reinterpret_cast<void**>(&texture))) ||
           FAILED(v->GetViewport(d,&viewport)) || FAILED(v->GetRenderTarget(d,&color)))return;
        detached=SUCCEEDED(v->SetRenderTarget(d,color,nullptr));
    }
    DepthRead8(const DepthRead8&)=delete;
    DepthRead8& operator=(const DepthRead8&)=delete;
    ~DepthRead8(){
        if(detached) {
            device->lpVtbl->SetRenderTarget(device,color,depth);
            device->lpVtbl->SetViewport(device,&viewport);
        }
        if(texture)texture->lpVtbl->Release(texture);
        if(depth)depth->lpVtbl->Release(depth);
        if(color)color->lpVtbl->Release(color);
    }
};
}
