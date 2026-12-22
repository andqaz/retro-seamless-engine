/**
 * Ресурсы D3D9Ex для кубических и объёмных текстур. Размер загрузки
 * проверяется по реальному уровню HAL. Один пакет содержит одну грань
 * либо непрерывный диапазон слоёв объёма без хостовых отступов.
 */
#include "d3d.hpp"
#include "../../guest/rsed3d/texture_layout.h"
#include <cstring>

HRESULT RseD3d::shape(std::span<const unsigned> data) {
    if (data.size() < 5 || !data[1] || data[1] >= shapes_.size() || textures_[data[1]])
        return D3DERR_INVALIDCALL;
    auto &s = shapes_[data[1]];
    if (data[0] == RD_SHAPE_CREATE) {
        if (data.size() != 8 || s.bytes || data[2] > 1)
            return D3DERR_INVALIDCALL;
        const bool cube = data[2] != 0;
        const auto w = data[3], h = data[4], d = data[5], levels = data[6];
        const auto fmt = D3DFORMAT(data[7]);
        rse_texture::Layout layout{};
        if (!levels || !layout.shape(w, h, d, levels, fmt, cube))
            return D3DERR_INVALIDCALL;
        if (layout.bytes > VbeDisplay::adapterBytes - allocated_)
            return D3DERR_OUTOFVIDEOMEMORY;
        auto hr = cube ? device_->CreateCubeTexture(w, levels, D3DUSAGE_DYNAMIC, fmt, D3DPOOL_DEFAULT,
                                                    &s.cube, nullptr)
                       : device_->CreateVolumeTexture(w, h, d, levels, D3DUSAGE_DYNAMIC, fmt, D3DPOOL_DEFAULT,
                                                      &s.volume, nullptr);
        if (SUCCEEDED(hr)) {
            s.bytes = layout.bytes;
            allocated_ += s.bytes;
        }
        return hr;
    }
    const unsigned level = data[2], first = data[3], count = data[4];
    if (!count || !s.bytes)
        return D3DERR_INVALIDCALL;
    unsigned width, height, unit;
    if (s.cube) {
        D3DSURFACE_DESC m{};
        if (level >= s.cube->GetLevelCount() || first >= 6 || count != 1 ||
            FAILED(s.cube->GetLevelDesc(level, &m)))
            return D3DERR_INVALIDCALL;
        width = m.Width;
        height = m.Height;
        unit = rse_texture::unit(m.Format);
    } else {
        D3DVOLUME_DESC m{};
        if (level >= s.volume->GetLevelCount() || FAILED(s.volume->GetLevelDesc(level, &m)) ||
            first >= m.Depth || count > m.Depth - first)
            return D3DERR_INVALIDCALL;
        width = m.Width;
        height = m.Height;
        unit = rse_texture::unit(m.Format);
    }
    const unsigned pitch = (width * unit + 3) & ~3u;
    if (data.size() != 5 + count * height * pitch / 4)
        return D3DERR_INVALIDCALL;
    D3DLOCKED_BOX lock{};
    if (s.cube) {
        D3DLOCKED_RECT rect{};
        auto hr = s.cube->LockRect(D3DCUBEMAP_FACES(first), level, &rect, nullptr, 0);
        if (FAILED(hr))
            return hr;
        lock = {rect.Pitch, int(height * rect.Pitch), rect.pBits};
    } else {
        D3DBOX box{0, 0, width, height, first, first + count};
        auto hr = s.volume->LockBox(level, &lock, &box, 0);
        if (FAILED(hr))
            return hr;
    }
    auto *src = reinterpret_cast<const BYTE *>(data.data() + 5);
    for (unsigned slice = 0; slice < count; ++slice) {
        auto *dst = static_cast<BYTE *>(lock.pBits) + size_t(slice) * lock.SlicePitch;
        for (unsigned y = 0; y < height; ++y, src += pitch)
            std::memcpy(dst + size_t(y) * lock.RowPitch, src, width * unit);
    }
    return s.cube ? s.cube->UnlockRect(D3DCUBEMAP_FACES(first), level) : s.volume->UnlockBox(level);
}
