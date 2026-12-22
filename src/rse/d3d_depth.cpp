/**
 * Поверхности глубины и трафарета D3D9Ex. Нулевой слот сохраняет исходную
 * поверхность устройства перед первой заменой. Ручные поверхности входят
 * в общий бюджет текстур и освобождаются только после снятия привязки.
 */
#include "d3d.hpp"
HRESULT RseD3d::depth(std::span<const unsigned> p) {
    if (p.size() < 2)
        return D3DERR_INVALIDCALL;
    const auto id = p[1];
    if (p[0] == RD_DEPTH_SET) {
        if (p.size() != 2 || id > noDepth || recording_)
            return D3DERR_INVALIDCALL;
        if (id == activeDepth_)
            return D3D_OK;
        if (id && id != noDepth && !depth_[id].surface)
            return D3DERR_INVALIDCALL;
        if (!depth_[0].surface) {
            auto hr = device_->GetDepthStencilSurface(&depth_[0].surface);
            if (FAILED(hr))
                return hr;
        }
        auto hr = device_->SetDepthStencilSurface(id == noDepth ? nullptr : depth_[id].surface.Get());
        if (SUCCEEDED(hr))
            activeDepth_ = id;
        return hr;
    }
    if (!id || id >= depthSlots)
        return D3DERR_INVALIDCALL;
    auto &z = depth_[id];
    if (p[0] == RD_DEPTH_FREE) {
        if (p.size() != 2 || !z.surface || id == activeDepth_)
            return D3DERR_INVALIDCALL;
        allocated_ -= z.bytes;
        z = {};
        return D3D_OK;
    }
    if (p.size() != 7 || z.surface || !p[2] || p[2] > 2048 || !p[3] || p[3] > 1536 ||
        (p[4] != D3DFMT_D24S8 && p[4] != D3DFMT_D16) || !validSamples(p[5]) || p[6] > 1)
        return D3DERR_INVALIDCALL;
    const unsigned bytes = p[2] * p[3] * (p[4] == D3DFMT_D16 ? 2 : 4) * (p[5] ? p[5] : 1);
    if (bytes > VbeDisplay::adapterBytes - allocated_)
        return D3DERR_OUTOFVIDEOMEMORY;
    auto hr = device_->CreateDepthStencilSurface(p[2], p[3], D3DFORMAT(p[4]), D3DMULTISAMPLE_TYPE(p[5]), 0,
                                                 p[6] != 0, &z.surface, nullptr);
    if (SUCCEEDED(hr)) {
        z.bytes = bytes;
        allocated_ += bytes;
    }
    return hr;
}