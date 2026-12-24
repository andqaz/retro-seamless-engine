/**
 * Память поверхностей DirectDraw и передача строк через очередь RSE.
 * Копии RGB565 преобразуются при обмене с X8R8G8B8. Лимит видеопамяти
 * учитывает и поверхность экрана, и прикреплённые текстуры и буферы.
 */
#include "yuv_overlay.hpp"
#ifdef RSE_WIN32_LAYER
#include "../../compat/enhance/async_scale7.hpp"
#include "mip_transfer.hpp"
#endif

namespace rse7 {
Surface *surfaces[textureSlots];
DDPIXELFORMAT rgb(DWORD bits, bool alpha) {
    DDPIXELFORMAT f{};
    f.dwSize = sizeof(f);
    if (bits == 8) {
        f.dwFlags = DDPF_RGB | DDPF_PALETTEINDEXED8;
        f.dwRGBBitCount = 8;
        return f;
    }
    f.dwFlags = DDPF_RGB | (alpha ? DDPF_ALPHAPIXELS : 0);
    f.dwRGBBitCount = bits;
    f.dwRBitMask = bits == 16 ? 0xf800 : 0xff0000;
    f.dwGBitMask = bits == 16 ? 0x7e0 : 0xff00;
    f.dwBBitMask = bits == 16 ? 31 : 255;
    f.dwRGBAlphaBitMask = alpha ? 0xff000000 : 0;
    return f;
}
DDPIXELFORMAT textureFormat(unsigned index) {
    if (index < 3)
        return rgb(index ? 32 : 16, index == 2);
    auto f = rgb(16);
    f.dwFlags |= DDPF_ALPHAPIXELS;
    const bool single = index == 3;
    f.dwRGBAlphaBitMask = single ? 0x8000 : 0xf000;
    f.dwRBitMask = single ? 0x7c00 : 0x0f00;
    f.dwGBitMask = single ? 0x03e0 : 0x00f0;
    f.dwBBitMask = single ? 0x001f : 0x000f;
    return f;
}
HRESULT makeSurface(Draw *d, DWORD w, DWORD h, DWORD caps, const DDPIXELFORMAT &f, Surface **out) {
    const bool video = (f.dwFlags & DDPF_FOURCC) != 0;
    const auto bits = video ? 16u : f.dwRGBBitCount;
    const bool depth = (caps & DDSCAPS_ZBUFFER) != 0;
    if (!w || !h || w > ((caps & DDSCAPS_TEXTURE) ? textureExtent : screenExtent) || h > ((caps & DDSCAPS_TEXTURE) ? textureExtent : 1536u) || f.dwSize != sizeof(f))
        return DDERR_INVALIDPARAMS;
    if (video) {
        if (!(caps & DDSCAPS_OVERLAY) || d->bits == 8 || (w & 1) ||
            (f.dwFourCC != yuv::yuy2 && f.dwFourCC != yuv::uyvy))
            return DDERR_INVALIDPIXELFORMAT;
    } else if (depth) {
        if (bits != 16 && bits != 24 && bits != 32)
            return DDERR_INVALIDPIXELFORMAT;
    } else if (bits == 8) {
        if (!(f.dwFlags & DDPF_PALETTEINDEXED8) || (f.dwFlags & DDPF_ALPHAPIXELS))
            return DDERR_INVALIDPIXELFORMAT;
    } else {
        auto ref = rgb(bits);
        if (bits == 16 && (f.dwFlags & DDPF_ALPHAPIXELS)) {
            if (!(caps & (DDSCAPS_TEXTURE | DDSCAPS_OFFSCREENPLAIN | DDSCAPS_OVERLAY)) ||
                (f.dwRGBAlphaBitMask != 0x8000 && f.dwRGBAlphaBitMask != 0xf000))
                return DDERR_INVALIDPIXELFORMAT;
            ref = textureFormat(f.dwRGBAlphaBitMask == 0x8000 ? 3 : 4);
        }
        if ((caps & DDSCAPS_OVERLAY) && bits == 32 &&
            f.dwRGBAlphaBitMask != ((f.dwFlags & DDPF_ALPHAPIXELS) ? 0xff000000u : 0u))
            return DDERR_INVALIDPIXELFORMAT;
        if ((bits != 16 && bits != 32) || !(f.dwFlags & DDPF_RGB) || f.dwRBitMask != ref.dwRBitMask ||
            f.dwGBitMask != ref.dwGBitMask || f.dwBBitMask != ref.dwBBitMask)
            return DDERR_INVALIDPIXELFORMAT;
    }
    const DWORD pitch = (w * (bits / 8) + 3) & ~3u;
    DWORD id = 1;
    while (id < _countof(surfaces) && surfaces[id])
        ++id;
    if (id == _countof(surfaces))
        return DDERR_OUTOFVIDEOMEMORY;
    if (!(caps & DDSCAPS_SYSTEMMEMORY) && pitch * h > availableVideoBytes()) {
        if ((caps & (DDSCAPS_VIDEOMEMORY | DDSCAPS_LOCALVIDMEM)) ||
            !(caps & (DDSCAPS_TEXTURE | DDSCAPS_OFFSCREENPLAIN)))
            return DDERR_OUTOFVIDEOMEMORY;
        caps |= DDSCAPS_SYSTEMMEMORY;
    }
    auto *s = allocate<Surface>();
    if (!s)
        return E_OUTOFMEMORY;
    s->data = static_cast<BYTE *>(VirtualAlloc(nullptr, pitch * h, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
    if (!s->data) {
        HeapFree(GetProcessHeap(), 0, s);
        return E_OUTOFMEMORY;
    }
    s->refs = 1;
    s->width = w;
    s->height = h;
    s->pitch = pitch;
    s->format = f;
    if (video)
        s->format.dwYUVBitCount = bits;
    s->caps = caps;
    s->draw = d;
    ++d->refs;
    if (caps & DDSCAPS_PRIMARYSURFACE)
        d->primary = s;
    s->handle = id;
    surfaces[id] = *out = s;
    return DD_OK;
}
void Surface::close() {
    if (dc)
        releaseDC(this, dc, false);
    detachOverlay(this);
    closeScreen(this);
    attachClipper(this, nullptr);
    drop(palette);
    if (draw->primary == this)
        draw->primary = nullptr;
    if (resident)
        send(RD_FREE, handle);
    surfaces[handle] = nullptr;
    drop(back);
    drop(depth);
    drop(draw);
    VirtualFree(data, 0, MEM_RELEASE);
}

namespace {
void convert(Surface *s, DWORD y, DWORD rows, unsigned *p, bool readback) {
    for (unsigned j = 0; j < rows; ++j) {
        auto *line = reinterpret_cast<WORD *>(s->data + (y + j) * s->pitch);
        for (unsigned x = 0; x < s->width; ++x, ++p) {
            if (readback)
                line[x] = WORD(((*p >> 8) & 0xf800) | ((*p >> 5) & 0x7e0) | ((*p >> 3) & 31));
            else {
                const unsigned v = line[x];
                unsigned color = ((v & 0xf800) << 8) | ((v & 0x7e0) << 5) | ((v & 31) << 3);
                *p = 0xff000000u | color | ((color >> 5) & 0x070007) | ((color >> 6) & 0x300);
            }
        }
    }
}
} // namespace
HRESULT transfer(Surface *s, bool readback) {
    if (!active || active->target != s || active->scene || s->locked)
        return DDERR_SURFACEBUSY;
    const bool narrow = s->format.dwRGBBitCount == 16;
    const unsigned limit = (RGL_WORDS - 11) / s->width;
    auto *temp = narrow ? static_cast<unsigned *>(
                              VirtualAlloc(nullptr, 4 * s->width * (s->height < limit ? s->height : limit),
                                           MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE))
                        : nullptr;
    if (narrow && !temp)
        return E_OUTOFMEMORY;
    HRESULT hr = DD_OK;
    for (unsigned y = 0; y < s->height; y += limit) {
        unsigned rows = s->height - y;
        if (rows > limit)
            rows = limit;
        auto *p = narrow ? temp : reinterpret_cast<unsigned *>(s->data + y * s->pitch);
        const unsigned bytes = 4 * rows * s->width;
        if (readback) {
            hr = readState(RD_BACK_ROWS, y, rows, p, bytes);
            if (SUCCEEDED(hr) && narrow)
                convert(s, y, rows, p, true);
        } else {
            if (narrow)
                convert(s, y, rows, p, false);
            const unsigned args[]{RD_BACK_ROWS, y, rows};
            hr = submit(args, 3, p, bytes);
        }
        if (FAILED(hr))
            break;
    }
    if (temp)
        VirtualFree(temp, 0, MEM_RELEASE);
    if (SUCCEEDED(hr))
        s->dirty = false;
    return hr;
}
HRESULT present(Surface *s) {
    if (!active || active->target != s)
        return DDERR_NOTINITIALIZED;
    if (s->locked || active->scene)
        return DDERR_SURFACEBUSY;
    const auto hr = s->dirty ? transfer(s, false) : DD_OK;
    if (FAILED(hr))
        return hr;
    // Ждём границу кадра в госте. В это время VMM обслуживает IRQ, звук и ввод.
    constexpr unsigned short pacingPort = 0x568c;
    constexpr unsigned char presentOperation = 3;
    __outbyte(pacingPort, presentOperation);
    while (__inbyte(pacingPort) == 1)
        _mm_pause();
    return presentSystemCursor(s->draw->window, false);
}
HRESULT bind(Device *d, DWORD stage, Surface *s) {
    if (stage >= 8 || (s && (s->locked || !(s->caps & DDSCAPS_TEXTURE) || s->draw != d->target->draw)))
        return DDERR_INVALIDPARAMS;
    if (s && s->format.dwRGBBitCount == 8)
        return DDERR_INVALIDPIXELFORMAT;
    if (recordTexture(stage, s)) return DD_OK;
    if (s && (!s->resident || s->dirty)) {
        // Значения форматов в ABI D3D9. Заголовки D3D7 и D3D9 несовместимы.
        enum : unsigned { argb8888 = 21, xrgb8888 = 22, rgb565 = 23, argb1555 = 25, argb4444 = 26 };
        const auto alpha = s->format.dwRGBAlphaBitMask;
        const unsigned format = s->format.dwRGBBitCount == 32 ? (alpha ? argb8888 : xrgb8888)
                                : alpha == 0x8000 ? argb1555 : alpha == 0xf000 ? argb4444 : rgb565;
        auto hr = uploadTexture(d, s, format);
        if (FAILED(hr))
            return hr;
        s->resident = true;
        s->dirty = false;
    }
#ifdef RSE_WIN32_LAYER
    if(s && stage==0 && !s->scaledTexture && rse::enhance::textureCache() && rse::enhance::upscaleEnabled()){
        const auto alpha=s->format.dwRGBAlphaBitMask;
        const unsigned format=s->format.dwRGBBitCount==32?(alpha?21u:22u):(alpha?25u:23u);
        if(auto* task=scaling::poll(*s,format)){
            if(SUCCEEDED(send(RD_FREE,s->handle))){
                s->resident=false;
                auto upload=transferMip(s->handle,s->width*4,s->height*4,1,0,format,
                    task->result.data(),s->width*4*(format==23?2:4),s->height*4,s->resident);
                if(SUCCEEDED(upload))s->scaledTexture=true;
                else {
                    if(s->resident){
                        auto release=send(RD_FREE,s->handle);
                        if(FAILED(release))return release;
                        s->resident=false;
                    }
                    const auto restore=uploadTexture(d,s,format);
                    if(FAILED(restore))return restore;
                }
            }
        }
    }
#endif
    auto hr = send(RD_TEXTURE, stage, s ? s->handle : 0);
    if (SUCCEEDED(hr)) {
        if (s)
            ++s->refs;
#ifdef RSE_WIN32_LAYER
        // Успешная загрузка ещё не означает, что материал дошёл до стадии текстурирования.
        if(s && s->scaledTexture && stage==0) {
            static thread_local unsigned bindings{};
            ++bindings;
            if((bindings&(bindings-1))==0)
                rse::mode("Bound4D7",s->width*4,s->height*4,hr);
        }
#endif
        drop(d->textures[stage]);
        d->textures[stage] = s;
    }
    return hr;
}
} // namespace rse7
