/**
 * Аппаратная генерация mip-уровней Direct3D 9 на хосте.
 * Проверяет команды гостя и учитывает полную цепочку в бюджете адаптера.
 * Загружает только открытый уровень через временную поверхность SYSTEMMEM.
 */
#include "d3d.hpp"
#include "../../guest/rsed3d/texture_layout.h"
#include <cstring>

HRESULT RseD3d::autoMip(std::span<const unsigned> p) {
    if (p.size() < 2 || !p[1] || p[1] >= textures_.size() || shapes_[p[1]].bytes)
        return D3DERR_INVALIDCALL;
    auto &texture = textures_[p[1]];
    if (p[0] == RD_AUTOGEN_CREATE) {
        if (texture || p.size() != 6 || (p[5] & ~D3DUSAGE_RENDERTARGET) != D3DUSAGE_AUTOGENMIPMAP)
            return D3DERR_INVALIDCALL;
        const auto fmt = D3DFORMAT(p[4]);
        rse_texture::Layout layout{};
        if (!rse_texture::targetFormat(fmt) || !layout.init(p[2], p[3], 0, fmt))
            return D3DERR_INVALIDCALL;
        if (layout.bytes > VbeDisplay::adapterBytes - allocated_)
            return D3DERR_OUTOFVIDEOMEMORY;
        if (api_->CheckDeviceFormat(adapter_, D3DDEVTYPE_HAL, D3DFMT_X8R8G8B8,
                                    p[5], D3DRTYPE_TEXTURE, fmt) != D3D_OK)
            return D3DERR_NOTAVAILABLE;
        const HRESULT hr = device_->CreateTexture(p[2], p[3], 0, p[5], fmt, D3DPOOL_DEFAULT, &texture, nullptr);
        if (SUCCEEDED(hr))
            allocated_ += layout.bytes;
        return hr;
    }
    D3DSURFACE_DESC desc{};
    if (!texture || FAILED(texture->GetLevelDesc(0, &desc)) || !(desc.Usage & D3DUSAGE_AUTOGENMIPMAP))
        return D3DERR_INVALIDCALL;
    if (p[0] == RD_AUTOGEN_FILTER && p.size() == 3 && (p[2] == D3DTEXF_POINT || p[2] == D3DTEXF_LINEAR))
        return texture->SetAutoGenFilterType(D3DTEXTUREFILTERTYPE(p[2]));
    if (p[0] != RD_AUTOGEN_GENERATE || p.size() != 2)
        return D3DERR_INVALIDCALL;
    texture->GenerateMipSubLevels();
    return D3D_OK;
}

HRESULT RseD3d::updateAutoMip(IDirect3DTexture9 *texture, const D3DSURFACE_DESC &desc, unsigned first,
                              unsigned rows, std::span<const unsigned> pixels) {
    if (pixels.size() != size_t(desc.Width) * rows || first >= desc.Height || rows > desc.Height - first)
        return D3DERR_INVALIDCALL;
    Ref<IDirect3DSurface9> src, dst;
    auto hr = texture->GetSurfaceLevel(0, &dst);
    if (FAILED(hr)) return hr;
    hr = device_->CreateOffscreenPlainSurface(desc.Width, rows, desc.Format, D3DPOOL_SYSTEMMEM, &src, nullptr);
    if (FAILED(hr)) return hr;
    D3DLOCKED_RECT area{};
    hr = src->LockRect(&area, nullptr, 0);
    if (FAILED(hr)) return hr;
    for (unsigned i = 0; i < rows; ++i)
        std::memcpy(static_cast<BYTE *>(area.pBits) + size_t(i) * area.Pitch,
                    pixels.data() + size_t(i) * desc.Width, desc.Width * 4);
    hr = src->UnlockRect();
    if (FAILED(hr)) return hr;
    POINT origin{0, LONG(first)};
    return device_->UpdateSurface(src.Get(), nullptr, dst.Get(), &origin);
}
