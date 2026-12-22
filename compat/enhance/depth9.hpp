/**
 * Читаемая поверхность глубины для собственного D3D9Ex HAL. Используется
 * только при обычной глубине D24S8 без MSAA. При отказе остаётся штатная Z.
 */
#pragma once
#include <d3d9.h>
#include <wrl/client.h>

namespace rse::enhance {
inline constexpr auto readableDepthFormat=static_cast<D3DFORMAT>(MAKEFOURCC('I','N','T','Z'));

/// Привязывает INTZ только после проверки формата и успешного создания ресурса.
/// Владение поверхностью передаётся устройству, текстура затем доступна через GetContainer.
inline bool attachDepth9(IDirect3DDevice9* device,UINT width,UINT height) {
    using Microsoft::WRL::ComPtr;
    const auto format=readableDepthFormat;
    ComPtr<IDirect3D9> api;
    D3DDEVICE_CREATION_PARAMETERS info{};
    D3DDISPLAYMODE mode{};
    if(FAILED(device->GetDirect3D(&api)) || FAILED(device->GetCreationParameters(&info)) ||
       FAILED(api->GetAdapterDisplayMode(info.AdapterOrdinal,&mode)) ||
       FAILED(api->CheckDeviceFormat(info.AdapterOrdinal,info.DeviceType,mode.Format,
          D3DUSAGE_DEPTHSTENCIL,D3DRTYPE_TEXTURE,format)))return false;
    ComPtr<IDirect3DTexture9> texture;
    ComPtr<IDirect3DSurface9> surface;
    return SUCCEEDED(device->CreateTexture(width,height,1,D3DUSAGE_DEPTHSTENCIL,
        format,D3DPOOL_DEFAULT,&texture,nullptr)) && SUCCEEDED(texture->GetSurfaceLevel(0,&surface)) &&
        SUCCEEDED(device->SetDepthStencilSurface(surface.Get()));
}
}
