// Читает и меняет параметры фиксированного конвейера на хосте.
// Декодирует только структуры известной длины, без гостевых указателей.
// Размеры и номера слотов проверяются до обращений к драйверу Windows.
#include "d3d.hpp"
#include "../../guest/rsed3d/protocol.h"
#include <cstring>
#include <chrono>
#ifdef RSE_WIN32_LAYER
#include "../../compat/enhance/scene_light.hpp"
#endif

namespace {
template <class T, class F> HRESULT transfer(std::span<unsigned> payload, bool read, F action) {
    if (payload.size_bytes() != sizeof(T))
        return D3DERR_INVALIDCALL;
    T value{};
    if (!read)
        std::memcpy(&value, payload.data(), sizeof(T));
    const auto hr = action(&value);
    if (read && SUCCEEDED(hr))
        std::memcpy(payload.data(), &value, sizeof(T));
    return hr;
}
bool validTransform(unsigned key) {
    return key == D3DTS_VIEW || key == D3DTS_PROJECTION ||
           (key >= D3DTS_TEXTURE0 && key <= D3DTS_TEXTURE7) ||
           (key >= D3DTS_WORLD && key <= 511);
}
}

HRESULT RseD3d::state(std::span<unsigned> words) {
    const bool read = words[0] == RD_QUERY;
    if (words.size() < (read ? 6u : 3u) ||
        (read && words[4] != (words.size() - 5) * sizeof(unsigned)))
        return D3DERR_INVALIDCALL;
    const auto opcode = words[read ? 1 : 0], slot = words[read ? 2 : 1];
    const auto key = read ? words[3] : 0;
    auto payload = words.subspan(read ? 5 : 2);
    switch (opcode) {
    case RD_VIEWPORT:
        if (read && !slot && !key)
            return transfer<D3DVIEWPORT9>(payload, true, [&](auto p) { return device_->GetViewport(p); });
        break;
    case RD_RASTER:
        if (read && !slot && !key)
            return transfer<D3DRASTER_STATUS>(payload, true, [&](auto p) {
                // У виртуального монитора 60 Гц. Резервируем 5% периода
                // для обратного хода независимо от частоты Present в игре.
                using namespace std::chrono;
                const auto us = duration_cast<microseconds>(steady_clock::now().time_since_epoch()).count();
                const auto phase = unsigned((us % 1000000) * 60 % 1000000);
                p->InVBlank = phase >= 950000;
                p->ScanLine = p->InVBlank ? 0 : UINT(uint64_t(phase) * height_ / 950000);
                return D3D_OK;
            });
        break;
    case RD_GAMMA:
        if (!slot && !key)
            return transfer<D3DGAMMARAMP>(payload, read, [&](auto p) {
                if (!read) {
                    gamma_ = *p;
                    gammaActive_ = true;
                } else if (gammaActive_) {
                    *p = gamma_;
                } else {
                    for (unsigned i = 0; i < 256; ++i)
                        p->red[i] = p->green[i] = p->blue[i] = WORD(i * 257);
                }
                return D3D_OK;
            });
        break;
    case RD_RENDER:
        if (read && slot <= D3DRS_BLENDOPALPHA)
            return transfer<DWORD>(payload, true, [&](auto p) {
                return device_->GetRenderState(D3DRENDERSTATETYPE(slot), p);
            });
        break;
    case RD_SAMPLER:
        if (read && samplerIndex(slot) < samplerCount && key <= D3DSAMP_DMAPOFFSET)
            return transfer<DWORD>(payload, true, [&](auto p) {
                return device_->GetSamplerState(slot, D3DSAMPLERSTATETYPE(key), p);
            });
        break;
    case RD_STAGE:
        if (read && slot < 8 && key <= D3DTSS_CONSTANT)
            return transfer<DWORD>(payload, true, [&](auto p) {
                return device_->GetTextureStageState(slot, D3DTEXTURESTAGESTATETYPE(key), p);
            });
        break;
    case RD_TRANSFORM:
    case RD_MULTIPLY:
        if (validTransform(slot) && (!read || opcode == RD_TRANSFORM))
            return transfer<D3DMATRIX>(payload, read, [&](auto p) {
                const auto type = D3DTRANSFORMSTATETYPE(slot);
                if (read) return device_->GetTransform(type, p);
                return opcode == RD_TRANSFORM ? device_->SetTransform(type, p)
                                              : device_->MultiplyTransform(type, p);
            });
        break;
    case RD_LIGHT:
        if (slot < maxLights)
            return transfer<D3DLIGHT9>(payload, read, [&](auto p) {
                if (read) return device_->GetLight(slot, p);
                if (p->Type < D3DLIGHT_POINT || p->Type > D3DLIGHT_DIRECTIONAL)
                    return D3DERR_INVALIDCALL;
#ifdef RSE_WIN32_LAYER
                if(rse::scene::light>0)*p=rse::scene::illuminate(*p);
#endif
                return device_->SetLight(slot, p);
            });
        break;
    case RD_ENABLE_LIGHT:
        if (slot < maxLights)
            return transfer<BOOL>(payload, read, [&](auto p) {
                return read ? device_->GetLightEnable(slot, p) : device_->LightEnable(slot, *p != FALSE);
            });
        break;
    case RD_MATERIAL:
        if (!slot)
            return transfer<D3DMATERIAL9>(payload, read, [&](auto p) {
                return read ? device_->GetMaterial(p) : device_->SetMaterial(p);
            });
        break;
    case RD_SCISSOR:
        if (!slot)
            return transfer<RECT>(payload, read, [&](auto p) {
                if (read) return device_->GetScissorRect(p);
                if (p->left < 0 || p->top < 0 || p->right <= p->left || p->bottom <= p->top ||
                    unsigned(p->right) > width_ || unsigned(p->bottom) > height_)
                    return D3DERR_INVALIDCALL;
                return device_->SetScissorRect(p);
            });
        break;
    case RD_CLIP:
        if (slot < maxClipPlanes)
            return transfer<std::array<float, 4>>(payload, read, [&](auto p) {
                return read ? device_->GetClipPlane(slot, p->data()) : device_->SetClipPlane(slot, p->data());
            });
        break;
    }
    return D3DERR_INVALIDCALL;
}
