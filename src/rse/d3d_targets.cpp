// Связывает поверхность кадра и текстуры D3DPOOL_DEFAULT в четырёх слотах вывода.
// Проверяет владельца и бюджет каждого ресурса до обращения к HAL.
#include "d3d.hpp"
#include <cstring>
#include "../../guest/rsed3d/protocol.h"
#include "../../guest/rsed3d/texture_layout.h"

namespace {
// Области проверяются повторно на хосте до передачи в драйвер GPU.
bool region(IDirect3DSurface9 *s, const unsigned *words, RECT &r) {
    D3DSURFACE_DESC m;
    if (FAILED(s->GetDesc(&m)) || words[0] >= words[2] || words[1] >= words[3] || words[2] > m.Width ||
        words[3] > m.Height)
        return false;
    r = {LONG(words[0]), LONG(words[1]), LONG(words[2]), LONG(words[3])};
    return true;
}
} // namespace

HRESULT RseD3d::target(std::span<const unsigned> p) {
    if (p.size() < 2 || (p[1] >= textures_.size() && p[1] != secondBackBuffer))
        return D3DERR_INVALIDCALL;
    const auto id = p[1];
    if (p[0] == RD_TARGET_CREATE) {
        if (p.size() != 5 || !id || id >= textures_.size() || textures_[id] || shapes_[id].bytes)
            return D3DERR_INVALIDCALL;
        rse_texture::Layout layout{};
        auto fmt = D3DFORMAT(p[4]);
        if (!rse_texture::targetFormat(fmt) || !layout.init(p[2], p[3], 1, fmt))
            return D3DERR_INVALIDCALL;
        if (allocated_ + layout.bytes > VbeDisplay::adapterBytes)
            return D3DERR_OUTOFVIDEOMEMORY;
        HRESULT hr = device_->CreateTexture(p[2], p[3], 1, D3DUSAGE_RENDERTARGET, fmt, D3DPOOL_DEFAULT,
                                            &textures_[id], nullptr);
        if (SUCCEEDED(hr))
            allocated_ += layout.bytes;
        return hr;
    }
    auto surface = [&](unsigned handle, Ref<IDirect3DSurface9> &out) -> HRESULT {
        if (!handle || handle == secondBackBuffer)
            return device_->GetBackBuffer(0, handle ? 1 : 0, D3DBACKBUFFER_TYPE_MONO, &out);
        if (handle >= textures_.size() || !textures_[handle])
            return D3DERR_INVALIDCALL;
        D3DSURFACE_DESC desc{};
        if (FAILED(textures_[handle]->GetLevelDesc(0, &desc)) || !(desc.Usage & D3DUSAGE_RENDERTARGET))
            return D3DERR_INVALIDCALL;
        return textures_[handle]->GetSurfaceLevel(0, &out);
    };
    Ref<IDirect3DSurface9> src, dst;
    if (p[0] == RD_TARGET && p.size() == 3 && p[2] && p[2] < maxColorTargets && !id)
        return device_->SetRenderTarget(p[2], nullptr);
    auto hr = surface(id, src);
    if (FAILED(hr))
        return hr;
    if (p[0] == RD_TARGET && (p.size() == 2 || p.size() == 3)) {
        const unsigned slot = p.size() == 3 ? p[2] : 0;
        if (slot >= maxColorTargets)
            return D3DERR_INVALIDCALL;
        D3DSURFACE_DESC next{};
        if (FAILED(src->GetDesc(&next)))
            return D3DERR_INVALIDCALL;
        for (unsigned i = 0; i < maxColorTargets; ++i) {
            if (slot == i)
                continue;
            Ref<IDirect3DSurface9> other;
            hr = device_->GetRenderTarget(i, &other);
            if (hr == D3DERR_NOTFOUND)
                continue;
            D3DSURFACE_DESC desc{};
            if (FAILED(hr) || !other || other.Get() == src.Get() || FAILED(other->GetDesc(&desc)) ||
                desc.Width != next.Width || desc.Height != next.Height ||
                desc.MultiSampleType != next.MultiSampleType)
                return D3DERR_INVALIDCALL;
        }
        return device_->SetRenderTarget(slot, src.Get());
    }
    if (p[0] == RD_FILL && p.size() == 3)
        return device_->ColorFill(src.Get(), nullptr, p[2]);
    RECT a{}, b{};
    if (p[0] == RD_FILL && p.size() == 7) {
        if (!region(src.Get(), p.data() + 3, a))
            return D3DERR_INVALIDCALL;
        return device_->ColorFill(src.Get(), &a, p[2]);
    }
    if (p[0] == RD_STRETCH && (p.size() == 4 || p.size() == 12) && id != p[2] && p[3] <= D3DTEXF_LINEAR) {
        hr = surface(p[2], dst);
        if (FAILED(hr))
            return hr;
        if (p.size() == 12) {
            if (!region(src.Get(), p.data() + 4, a) || !region(dst.Get(), p.data() + 8, b))
                return D3DERR_INVALIDCALL;
            return device_->StretchRect(src.Get(), &a, dst.Get(), &b, D3DTEXTUREFILTERTYPE(p[3]));
        }
        return device_->StretchRect(src.Get(), nullptr, dst.Get(), nullptr, D3DTEXTUREFILTERTYPE(p[3]));
    }
    return D3DERR_INVALIDCALL;
}

// Чтение текстуры вывода и обновление прямоугольника из системной памяти.
// Размер временной поверхности ограничен реальными габаритами цели HAL.
HRESULT RseD3d::targetRows(std::span<unsigned> p) {
    const bool read = p[0] == RD_QUERY;
    const unsigned header = read ? 5 : 6;
    if (p.size() <= header)
        return D3DERR_INVALIDCALL;
    const auto id = p[read ? 2 : 1];
    Ref<IDirect3DSurface9> target;
    if (id == secondBackBuffer) {
        auto hr = device_->GetBackBuffer(0, 1, D3DBACKBUFFER_TYPE_MONO, &target);
        if (FAILED(hr))
            return hr;
    } else if (id) {
        if (id >= textures_.size() || !textures_[id])
            return D3DERR_INVALIDCALL;
        auto hr = textures_[id]->GetSurfaceLevel(0, &target);
        if (FAILED(hr))
            return hr;
    } else {
        if (read)
            return D3DERR_INVALIDCALL;
        auto hr = device_->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &target);
        if (FAILED(hr))
            return hr;
    }
    D3DSURFACE_DESC m;
    if (FAILED(target->GetDesc(&m)) || !(m.Usage & D3DUSAGE_RENDERTARGET) || m.MultiSampleType ||
        !rse_texture::targetFormat(m.Format))
        return D3DERR_INVALIDCALL;
    RECT r{0, 0, LONG(m.Width), LONG(m.Height)};
    if (read) {
        if (p[3] || p[4] != m.Width * m.Height * 4)
            return D3DERR_INVALIDCALL;
    } else if (!region(target.Get(), p.data() + 2, r))
        return D3DERR_INVALIDCALL;
    const unsigned w = r.right - r.left, h = r.bottom - r.top;
    if (p.size() - header != w * h)
        return D3DERR_INVALIDCALL;
    Ref<IDirect3DSurface9> system;
    HRESULT hr = device_->CreateOffscreenPlainSurface(w, h, m.Format, D3DPOOL_SYSTEMMEM, &system, nullptr);
    if (FAILED(hr))
        return hr;
    if (read) {
        hr = device_->GetRenderTargetData(target.Get(), system.Get());
        if (FAILED(hr))
            return hr;
    }
    D3DLOCKED_RECT bits{};
    hr = system->LockRect(&bits, nullptr, read ? D3DLOCK_READONLY : 0);
    if (FAILED(hr))
        return hr;
    for (unsigned y = 0; y < h; ++y) {
        auto *row = static_cast<BYTE *>(bits.pBits) + size_t(y) * bits.Pitch;
        auto *cpu = p.data() + header + y * w;
        if (read)
            std::memcpy(cpu, row, w * 4);
        else
            std::memcpy(row, cpu, w * 4);
    }
    hr = system->UnlockRect();
    if (FAILED(hr) || read)
        return hr;
    POINT point{r.left, r.top};
    return device_->UpdateSurface(system.Get(), nullptr, target.Get(), &point);
}

// Дополнительная цепочка публикует собственную цель без изменения содержимого
// основного обратного буфера. Виртуальный монитор показывает последний Present.
HRESULT RseD3d::presentTarget(unsigned id, VgaPorts::GlFrame &frame) {
    if (!id || id >= textures_.size() || !textures_[id])
        return D3DERR_INVALIDCALL;
    D3DSURFACE_DESC d{}, cached{};
    if (FAILED(textures_[id]->GetLevelDesc(0, &d)) || !(d.Usage & D3DUSAGE_RENDERTARGET) ||
        d.MultiSampleType || !rse_texture::targetFormat(d.Format))
        return D3DERR_INVALIDCALL;
    Ref<IDirect3DSurface9> target;
    auto hr = textures_[id]->GetSurfaceLevel(0, &target);
    if (FAILED(hr))
        return hr;
    if (!targetStaging_ || FAILED(targetStaging_->GetDesc(&cached)) || cached.Width != d.Width ||
        cached.Height != d.Height || cached.Format != d.Format) {
        targetStaging_.Reset();
        hr = device_->CreateOffscreenPlainSurface(d.Width, d.Height, d.Format, D3DPOOL_SYSTEMMEM,
                                                  &targetStaging_, nullptr);
        if (FAILED(hr))
            return hr;
    }
    hr = device_->GetRenderTargetData(target.Get(), targetStaging_.Get());
    if (FAILED(hr))
        return hr;
    D3DLOCKED_RECT data{};
    hr = targetStaging_->LockRect(&data, nullptr, D3DLOCK_READONLY);
    if (FAILED(hr))
        return hr;
    frame.cursor.clear();
    frame.pixels.resize(d.Width * d.Height);
    for (unsigned y = 0; y < d.Height; ++y)
        std::memcpy(frame.pixels.data() + d.Width * (d.Height - 1 - y),
                    static_cast<BYTE *>(data.pBits) + size_t(y) * data.Pitch, d.Width * 4);
    hr = targetStaging_->UnlockRect();
    if (FAILED(hr))
        return hr;
    frame.width = d.Width;
    frame.height = d.Height;
    ++frame.serial;
    return D3D_OK;
}

// Доступ DirectDraw к обратному буферу. Копирование разбито на полосы,
// чтобы даже Full HD не превышал размер пакета RGL.
HRESULT RseD3d::rows(std::span<unsigned> p) {
    const bool read = p[0] == RD_QUERY;
    const unsigned header = read ? 5 : 3;
    if (p.size() <= header || !staging_)
        return D3DERR_INVALIDCALL;
    const unsigned y = p[read ? 2 : 1], count = p[read ? 3 : 2];
    if (y >= height_ || !count || count > height_ - y || p.size() - header != count * width_ ||
        (read && p[4] != count * width_ * 4))
        return D3DERR_INVALIDCALL;
    if (read) {
        const auto hr = capture();
        if (FAILED(hr))
            return hr;
    }
    RECT area{0, LONG(y), LONG(width_), LONG(y + count)};
    D3DLOCKED_RECT bits{};
    HRESULT hr = staging_->LockRect(&bits, &area, read ? D3DLOCK_READONLY : 0);
    if (FAILED(hr))
        return hr;
    for (unsigned i = 0; i < count; ++i) {
        auto *cpu = p.data() + header + i * width_;
        auto *gpu = static_cast<BYTE *>(bits.pBits) + size_t(i) * bits.Pitch;
        if (read)
            std::memcpy(cpu, gpu, width_ * 4);
        else
            std::memcpy(gpu, cpu, width_ * 4);
    }
    hr = staging_->UnlockRect();
    if (FAILED(hr) || read)
        return hr;
    Ref<IDirect3DSurface9> back;
    hr = device_->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &back);
    if (FAILED(hr))
        return hr;
    POINT point{0, LONG(y)};
    return device_->UpdateSurface(staging_.Get(), &area, back.Get(), &point);
}
