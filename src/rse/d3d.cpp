// Транслятор очереди RSE в аппаратный D3D9 хоста. Проверяет длины до
// обращения к драйверу и ограничивает суммарный объём текстур гостя.
#include "d3d.hpp"
#ifdef RSE_WIN32_LAYER
#include "../../compat/filter.hpp"
#endif
#include "d3d_cursor.hpp"
#include "../../guest/rsed3d/protocol.h"
#include "../../guest/rsed3d/texture_layout.h"
#include <algorithm>
#include <bit>
#include <cstdio>
#include <cstring>

void RseD3d::close() {
#ifdef RSE_WIN32_LAYER
    enhance_={};
#endif
    for (auto &z : depth_)
        z = {};
    activeDepth_ = 0;
    gammaActive_ = false;
    scanout_ = {};
    clearBlocks();
    clearPrograms();
    instanceVertices_.Reset();
    instanceIndices_.Reset();
    for (auto &q : queries_)
        q.Reset();
    for (auto &texture : textures_)
        texture.Reset();
    for (auto &s : shapes_)
        s = {};
    resolved_.Reset();
    targetStaging_.Reset();
    staging_.Reset();
    defaults_.Reset();
    device_.Reset();
    api_.Reset();
    if (window_)
        DestroyWindow(window_);
    window_ = nullptr;
    stride_ = allocated_ = 0;
}

// Выбор для проверки возможностей и создания устройства должен совпадать.
static UINT selectAdapter(IDirect3D9 *api) {
    for (UINT i = 0; i < api->GetAdapterCount(); ++i) {
        D3DADAPTER_IDENTIFIER9 candidate{};
        if (SUCCEEDED(api->GetAdapterIdentifier(i, 0, &candidate)) && candidate.VendorId == 0x10de &&
            std::strstr(candidate.Description, "RTX 5080"))
            return i;
    }
    return D3DADAPTER_DEFAULT;
}

static HRESULT checkSamples(IDirect3D9 *api, UINT adapter, unsigned samples) {
    if (!api || !validSamples(samples))
        return D3DERR_NOTAVAILABLE;
    for (auto format : {D3DFMT_X8R8G8B8, D3DFMT_D24S8}) {
        const auto hr = api->CheckDeviceMultiSampleType(adapter, D3DDEVTYPE_HAL, format, TRUE,
                                                        D3DMULTISAMPLE_TYPE(samples), nullptr);
        if (FAILED(hr))
            return hr;
    }
    return D3D_OK;
}

HRESULT RseD3d::open(unsigned width, unsigned height, unsigned samples, unsigned buffers) {
    if (!validSamples(samples) || width < 64 || height < 64 || width > screenExtent || height > 1536)
        return D3DERR_INVALIDCALL;
    close();
    if (FAILED(Direct3DCreate9Ex(D3D_SDK_VERSION, &api_)))
        return D3DERR_NOTAVAILABLE;
    // Порядок адаптеров может измениться при переключении основного экрана.
    adapter_ = selectAdapter(api_.Get());
    MONITORINFO monitor{};
    monitor.cbSize = sizeof(monitor);
    GetMonitorInfoW(api_->GetAdapterMonitor(adapter_), &monitor);
    window_ = CreateWindowExW(WS_EX_TOOLWINDOW, L"STATIC", L"RSE D3D9", WS_POPUP, monitor.rcMonitor.left,
                              monitor.rcMonitor.top, width, height, nullptr, nullptr,
                              GetModuleHandleW(nullptr), nullptr);
    if (!window_)
        return D3DERR_NOTAVAILABLE;
    return configure(width, height, false, samples, buffers);
}

// Reset сохраняет управляемые текстуры и заменяет только поверхности вывода.
HRESULT RseD3d::configure(unsigned width, unsigned height, bool reset, unsigned samples, unsigned buffers) {
    if (!validSamples(samples) || width < 64 || height < 64 || width > screenExtent || height > 1536)
        return D3DERR_INVALIDCALL;
    if (samples && FAILED(checkSamples(api_.Get(), adapter_, samples)))
        return D3DERR_NOTAVAILABLE;
    D3DPRESENT_PARAMETERS pp{};
    pp.MultiSampleType = D3DMULTISAMPLE_TYPE(samples);
    pp.Windowed = TRUE;
    pp.BackBufferWidth = width;
    pp.BackBufferHeight = height;
    pp.BackBufferFormat = D3DFMT_X8R8G8B8;
    pp.BackBufferCount = buffers;
    pp.SwapEffect = buffers == 2 ? D3DSWAPEFFECT_FLIP : D3DSWAPEFFECT_DISCARD;
    pp.EnableAutoDepthStencil = TRUE;
    pp.AutoDepthStencilFormat = D3DFMT_D24S8;
    pp.hDeviceWindow = window_;
    pp.PresentationInterval = D3DPRESENT_INTERVAL_IMMEDIATE;
    Ref<IDirect3DSurface9> staging;
    if (reset) {
        HRESULT hr = device_->CreateOffscreenPlainSurface(width, height, pp.BackBufferFormat,
                                                          D3DPOOL_SYSTEMMEM, &staging, nullptr);
        if (FAILED(hr))
            return hr;
        if (activeDepth_)
            return D3DERR_INVALIDCALL;
#ifdef RSE_WIN32_LAYER
        enhance_={};
#endif
        depth_[0].surface.Reset();
        clearBlocks();
        resolved_.Reset();
        // ResetEx сохраняет ресурсы и состояния. Старые API ожидают сброс
        // конвейера, но должны по-прежнему видеть управляемые текстуры.
        hr = device_->ResetEx(&pp, nullptr);
        if (FAILED(hr))
            return hr;
        hr = defaults_->Apply();
        if (FAILED(hr))
            return hr;
        D3DVIEWPORT9 vp{0, 0, width, height, 0.f, 1.f};
        RECT scissor{0, 0, LONG(width), LONG(height)};
        hr = device_->SetViewport(&vp);
        if (FAILED(hr))
            return hr;
        hr = device_->SetScissorRect(&scissor);
        if (FAILED(hr))
            return hr;
#ifdef RSE_WIN32_LAYER
        if(!samples && rse::enhance::settings().geometry>0)
            rse::enhance::attachDepth9(device_.Get(),width,height);
#endif
        gammaActive_ = false;
        staging_ = std::move(staging);
        width_ = width;
        height_ = height;
        boundLayout_ = 0;
        stride_ = 0;
        return D3D_OK;
    }
    D3DADAPTER_IDENTIFIER9 id{};
    api_->GetAdapterIdentifier(adapter_, 0, &id);
    D3DCAPS9 caps{};
    HRESULT hr = api_->GetDeviceCaps(adapter_, D3DDEVTYPE_HAL, &caps);
    if (FAILED(hr) || caps.NumSimultaneousRTs < maxColorTargets ||
        caps.VertexShaderVersion < D3DVS_VERSION(3, 0) || caps.PixelShaderVersion < D3DPS_VERSION(3, 0)) {
        std::fprintf(stderr, "RSE D3D9 adapter %u %s lacks SM3 (caps 0x%08lX)\n", adapter_, id.Description,
                     hr);
        close();
        return D3DERR_NOTAVAILABLE;
    }
    // Обычные Draw остаются аппаратными. Только синхронный ProcessVertices
    // нуждается в переключении обработки вершин для возврата данных в RAM.
    hr = api_->CreateDeviceEx(adapter_, D3DDEVTYPE_HAL, window_, D3DCREATE_MIXED_VERTEXPROCESSING, &pp,
                              nullptr, &device_);
    if (FAILED(hr)) {
        D3DDISPLAYMODE mode{};
        const auto status = api_->GetAdapterDisplayMode(adapter_, &mode);
        std::fprintf(stderr,
                     "RSE D3D9 CreateDevice failed 0x%08lX adapter=%u %s desktop=%ux%u@%u format=%u "
                     "modeHr=0x%08lX target=%ux%u window=%d\n",
                     hr, adapter_, id.Description, mode.Width, mode.Height, mode.RefreshRate,
                     unsigned(mode.Format), status, width, height, IsWindow(window_));
        close();
        return hr;
    }
#ifdef RSE_WIN32_LAYER
    if(!samples && rse::enhance::settings().geometry>0)
        rse::enhance::attachDepth9(device_.Get(),width,height);
    D3DCAPS9 filtering{};
    device_->GetDeviceCaps(&filtering);
    maxFilter_=(filtering.TextureFilterCaps&D3DPTFILTERCAPS_MINFANISOTROPIC)
        ? (std::min)(unsigned(filtering.MaxAnisotropy),rse::anisotropy()):0;
    mipLinear_=rse::smoothMips() && (filtering.TextureFilterCaps&D3DPTFILTERCAPS_MIPFLINEAR);
#endif
    if (device_->GetSoftwareVertexProcessing() && FAILED(hr = device_->SetSoftwareVertexProcessing(FALSE))) {
        close();
        return hr;
    }
    hr = device_->CreateOffscreenPlainSurface(width, height, pp.BackBufferFormat, D3DPOOL_SYSTEMMEM,
                                              &staging_, nullptr);
    if (FAILED(hr)) {
        std::fprintf(stderr, "RSE D3D9 staging surface failed 0x%08lX\n", hr);
        close();
        return hr;
    }
    hr = device_->CreateStateBlock(D3DSBT_ALL, &defaults_);
    if (FAILED(hr)) {
        close();
        return hr;
    }
    std::fprintf(stderr, "RSE D3D9Ex HAL: %s %ux%u\n", id.Description, width, height);
    width_ = width;
    height_ = height;
    return D3D_OK;
}

HRESULT RseD3d::capture() {
    Ref<IDirect3DSurface9> back;
    HRESULT hr = device_->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &back);
    if (FAILED(hr))
        return hr;
    // GetRenderTargetData принимает только одиночные выборки. Resolve на GPU
    // сохраняет покрытие краёв и не требует пересылки всех выборок в гостя.
    D3DSURFACE_DESC desc{};
    if (FAILED(hr = back->GetDesc(&desc)))
        return hr;
    if (desc.MultiSampleType != D3DMULTISAMPLE_NONE) {
        if (!resolved_) {
            hr = device_->CreateRenderTarget(width_, height_, desc.Format, D3DMULTISAMPLE_NONE, 0, FALSE,
                                             &resolved_, nullptr);
            if (FAILED(hr))
                return hr;
        }
        hr = device_->StretchRect(back.Get(), nullptr, resolved_.Get(), nullptr, D3DTEXF_NONE);
        if (FAILED(hr))
            return hr;
    }
    return device_->GetRenderTargetData(resolved_ ? resolved_.Get() : back.Get(), staging_.Get());
}

HRESULT RseD3d::present(VgaPorts::GlFrame &frame) {
    HRESULT hr = capture();
    if (FAILED(hr))
        return hr;
    D3DLOCKED_RECT rect{};
    hr = staging_->LockRect(&rect, nullptr, D3DLOCK_READONLY);
    if (FAILED(hr))
        return hr;
    frame.pixels.resize(width_ * height_);
    frame.width = width_;
    frame.height = height_;
    for (unsigned y = 0; y < height_; ++y)
        std::memcpy(frame.pixels.data() + (height_ - 1 - y) * width_,
                    static_cast<const char *>(rect.pBits) + y * rect.Pitch, width_ * 4);
    staging_->UnlockRect();
    // Таблица относится только к виртуальному дисплею. Цвета рабочего стола
    // хоста, заднего буфера и независимого указателя остаются исходными.
    if (gammaActive_) {
        for (auto &pixel : frame.pixels) {
            const auto r = gamma_.red[(pixel >> 16) & 255] >> 8;
            const auto g = gamma_.green[(pixel >> 8) & 255] >> 8;
            const auto b = gamma_.blue[pixel & 255] >> 8;
            pixel = (pixel & 0xff000000u) | (r << 16) | (g << 8) | b;
        }
    }
    ++frame.serial;
    return device_->Present(nullptr, nullptr, nullptr, nullptr);
}

HRESULT RseD3d::upload(std::span<const unsigned> data) {
    const bool split = data[0] == RD_MIP_ROWS;
    const bool extended = split || data[0] == RD_MIP_UPLOAD;
    const unsigned header = split ? 9 : extended ? 7 : 4;
    if (data.size() < header)
        return D3DERR_INVALIDCALL;
    const unsigned id = data[1], w = data[2], h = data[3];
    const unsigned levels = extended ? data[4] : 1, level = extended ? data[5] : 0;
    const auto format = extended ? D3DFORMAT(data[6]) : D3DFMT_A8R8G8B8;
    rse_texture::Layout layout{};
    if (!id || id >= textures_.size() || level >= levels || !layout.init(w, h, levels, format))
        return D3DERR_INVALIDCALL;
    const auto &mip = layout.level[level];
    const unsigned first = split ? data[7] : 0;
    const unsigned rows = split ? data[8] : mip.rows;
    if (first >= mip.rows || !rows || rows > mip.rows - first ||
        data.size() != header + rows * mip.pitch / 4)
        return D3DERR_INVALIDCALL;
    auto &texture = textures_[id];
    Ref<IDirect3DTexture9> candidate;
    if (shapes_[id].bytes)
        return D3DERR_INVALIDCALL;
    if (!texture) {
        if (allocated_ + layout.bytes > VbeDisplay::adapterBytes)
            return D3DERR_OUTOFVIDEOMEMORY;
        HRESULT hr = device_->CreateTexture(w, h, levels, D3DUSAGE_DYNAMIC, format, D3DPOOL_DEFAULT,
                                            &candidate, nullptr);
        if (FAILED(hr))
            return hr;
    }
    auto *target = texture ? texture.Get() : candidate.Get();
    D3DSURFACE_DESC desc{};
    if (FAILED(target->GetLevelDesc(0, &desc)) || desc.Width != w || desc.Height != h ||
        desc.Format != format || target->GetLevelCount() != levels)
        return D3DERR_INVALIDCALL;
    if (desc.Usage & D3DUSAGE_AUTOGENMIPMAP) {
        if (level || (desc.Usage & D3DUSAGE_RENDERTARGET) || !rse_texture::targetFormat(format))
            return D3DERR_INVALIDCALL;
        return updateAutoMip(target, desc, first, rows, data.subspan(header));
    }
    D3DLOCKED_RECT rect{};
    RECT region{0, LONG(first * layout.block), LONG(mip.width),
                LONG((std::min)(mip.height, (first + rows) * layout.block))};
    HRESULT hr = target->LockRect(level, &rect, split ? &region : nullptr, 0);
    if (FAILED(hr))
        return hr;
    // Упаковка строк драйвером GPU может отличаться от DWORD-выравнивания очереди.
    const unsigned rowBytes = ((mip.width + layout.block - 1) / layout.block) * layout.element;
    if (rect.Pitch < int(rowBytes)) {
        target->UnlockRect(level);
        return D3DERR_INVALIDCALL;
    }
    const auto *src = reinterpret_cast<const BYTE *>(data.data() + header);
    for (unsigned y = 0; y < rows; ++y)
        std::memcpy(static_cast<BYTE *>(rect.pBits) + size_t(y) * rect.Pitch, src + y * mip.pitch, rowBytes);
    hr = target->UnlockRect(level);
    if (SUCCEEDED(hr) && candidate) {
        texture = std::move(candidate);
        allocated_ += layout.bytes;
    }
    return hr;
}

HRESULT RseD3d::execute(std::span<unsigned> p, VgaPorts::GlFrame &frame) {
    const auto n = p.size();
    if (!n)
        return D3DERR_INVALIDCALL;
    if (n > 5 && p[0] == RD_QUERY && p[1] == RD_FRONT_ROWS) {
        const unsigned y = p[2], rows = p[3];
        if (!frame.active() || y >= frame.height || !rows || rows > frame.height - y ||
            p[4] != 4 * frame.width * rows || n != 5 + frame.width * rows)
            return D3DERR_INVALIDCALL;
        for (unsigned row = 0; row < rows; ++row)
            std::memcpy(p.data() + 5 + row * frame.width,
                        frame.pixels.data() + (frame.height - 1 - y - row) * frame.width, frame.width * 4);
        return D3D_OK;
    }
    if (p[0] == RD_2D_CURSOR) {
        if (device_ || (n != 1 && !rse_cursor::valid(p)))
            return D3DERR_INVALIDCALL;
        if (n == 1) frame.cursor.clear();
        else if (frame.separateCursor) frame.cursor.assign(p.begin(),p.end());
        return D3D_OK;
    }
    if (p[0] == RD_2D_ROWS || p[0] == RD_2D_PALETTE || p[0] == RD_2D_CLOSE)
        return device_ ? D3DERR_INVALIDCALL : scanout(p, frame);
    const bool extendedCheck = p[0] == RD_CHECK_CONVERSION || p[0] == RD_CHECK_AUTOGEN;
    if (p[0] == RD_CHECK_MSAA || p[0] == RD_CHECK_VERTEX_TEXTURE || extendedCheck) {
        if (n != (extendedCheck ? 3u : 2u)) return D3DERR_INVALIDCALL;
        auto check = [&](IDirect3D9 *api, UINT adapter) -> HRESULT {
            if (p[0] == RD_CHECK_MSAA)
                return validSamples(p[1]) ? checkSamples(api, adapter, p[1]) : D3DERR_INVALIDCALL;
            const auto format = D3DFORMAT(p[1]);
            if (extendedCheck) {
                if (!rse_texture::targetFormat(format)) return D3DERR_NOTAVAILABLE;
                if (p[0] == RD_CHECK_CONVERSION)
                    return rse_texture::targetFormat(D3DFORMAT(p[2])) ?
                        api->CheckDeviceFormatConversion(adapter, D3DDEVTYPE_HAL, format, D3DFORMAT(p[2])) :
                        D3DERR_NOTAVAILABLE;
                if ((p[2] & ~D3DUSAGE_RENDERTARGET) != D3DUSAGE_AUTOGENMIPMAP) return D3DERR_INVALIDCALL;
                return api->CheckDeviceFormat(adapter, D3DDEVTYPE_HAL, D3DFMT_X8R8G8B8,
                                              p[2], D3DRTYPE_TEXTURE, format);
            }
            if (!rse_texture::unit(format) || rse_texture::indexed(format)) return D3DERR_NOTAVAILABLE;
            return api->CheckDeviceFormat(adapter, D3DDEVTYPE_HAL, D3DFMT_X8R8G8B8,
                                          D3DUSAGE_QUERY_VERTEXTEXTURE, D3DRTYPE_TEXTURE, format);
        };
        if (api_) return check(api_.Get(), adapter_);
        Ref<IDirect3D9Ex> probe;
        if (FAILED(Direct3DCreate9Ex(D3D_SDK_VERSION, &probe)) || !probe)
            return D3DERR_NOTAVAILABLE;
        return check(probe.Get(), selectAdapter(probe.Get()));
    }
    const bool doubleBack = n == 5 && !p[3] && p[4] == 2;
    if (p[0] == RD_OPEN && (n == 3 || n == 4 || doubleBack)) {
        HRESULT hr = open(p[1], p[2], n == 4 ? p[3] : 0, doubleBack ? 2 : 1);
        if (FAILED(hr))
            std::fprintf(stderr, "RSE D3D9 open %ux%u failed 0x%08lX\n", p[1], p[2], hr);
        return hr;
    }
    if (p[0] == RD_CLOSE && n == 1) {
        close();
        frame.cursor.clear();
        frame.pixels.clear();
        return D3D_OK;
    }
    if (!device_)
        return D3DERR_DEVICELOST;
    if (p[0] == RD_BATCH) {
        // Пустая серия проверяет совместимость с клиентом. До первого
        // вызова HAL проверяем границы всех команд и запрещаем рекурсию.
        if (recording_ || n > batchWords)
            return D3DERR_INVALIDCALL;
        unsigned commands = 0;
        for (size_t i = 1; i < n;) {
            const auto size = p[i++];
            if (!size || size > n - i || !batchOperation(p[i]) || ++commands > batchLimit)
                return D3DERR_INVALIDCALL;
            i += size;
        }
        for (size_t i = 1; i < n;) {
            const auto size = p[i++];
            const auto hr = execute(p.subspan(i, size), frame);
            if (FAILED(hr))
                return hr;
            i += size;
        }
        return D3D_OK;
    }
    if (p[0] == RD_BLOCK)
        return block(p);
    // Привязки ресурсов имеют отдельные счётчики и кэши внутри гостя.
    // До записи таких привязок исключаем рассинхронизацию через BeginStateBlock.
    if (recording_ && (p[0] == RD_TEXTURE || p[0] == RD_FVF || p[0] == RD_PROGRAM_BIND || p[0] == RD_TARGET ||
                       p[0] == RD_RESET))
        return D3DERR_INVALIDCALL;
    switch (p[0]) {
    case RD_RESET:
        if (n == 3 || n == 4 || doubleBack)
            return configure(p[1], p[2], true, n == 4 ? p[3] : 0, doubleBack ? 2 : 1);
        break;
    case RD_SOFTWARE_VERTEX:
        if (n == 2 && p[1] <= 1)
            return device_->SetSoftwareVertexProcessing(BOOL(p[1]));
        break;
    case RD_TEST:
        if (n == 1)
            return device_->TestCooperativeLevel();
        break;
    case RD_BEGIN:
        if (n == 1)
            return device_->BeginScene();
        break;
    case RD_END:
        if (n == 1)
            return device_->EndScene();
        break;
    case RD_PRESENT_TARGET:
        return n == 2 ? presentTarget(p[1], frame) : D3DERR_INVALIDCALL;
    case RD_SYSTEM_CURSOR:
    case RD_CURSOR_PRESENT:
    case RD_PRESENT:
        if (n == 1 && p[0] == RD_PRESENT) {
            frame.cursor.clear();
            return present(frame);
        }
        if (rse_cursor::valid(p)) {
            const auto hr = present(frame);
            if (SUCCEEDED(hr)) {
                if (frame.separateCursor && p[0] != RD_PRESENT) {
                    frame.cursor.assign(p.begin(), p.end());
                } else {
                    frame.cursor.clear();
                    rse_cursor::compose(frame, p);
                }
            }
            return hr;
        }
        break;
    case RD_CLEAR:
        if (n > 5 && !(p[1] & ~7u) && (n - 5) % 4 == 0 && n <= 5 + 4096 * 4) {
            std::vector<D3DRECT> regions((n - 5) / 4);
            std::memcpy(regions.data(), p.data() + 5, (n - 5) * 4);
            for (const auto &r : regions)
                if (r.x1 < 0 || r.y1 < 0 || r.x2 <= r.x1 || r.y2 <= r.y1)
                    return D3DERR_INVALIDCALL;
            return device_->Clear(DWORD(regions.size()), regions.data(), p[1], p[2],
                                  std::bit_cast<float>(p[3]), p[4]);
        }
        if (n == 5 && !(p[1] & ~7u))
            return device_->Clear(0, nullptr, p[1], p[2], std::bit_cast<float>(p[3]), p[4]);
        break;
    case RD_FVF:
        if (n == 2 && vertexBytes(p[1])) {
            HRESULT hr = device_->SetFVF(p[1]);
            if (SUCCEEDED(hr)) {
                boundLayout_ = 0;
                stride_ = vertexBytes(p[1]);
            }
            return hr;
        }
        break;
    case RD_DEPTH_SET:
    case RD_DEPTH_CREATE:
    case RD_DEPTH_FREE:
        return depth(p);
    case RD_CLIP_STATUS:
        if (n == 3) {
            D3DCLIPSTATUS9 status{p[1], p[2]};
            return device_->SetClipStatus(&status);
        }
        break;
    case RD_INSTANCED:
        if (recording_)
            return D3DERR_INVALIDCALL;
        return instances(p);
    case RD_INDEXED: {
        if (n < 5 || !stride_ || !p[3] || p[3] > 65536)
            break;
        unsigned count = vertexCount(p[1], p[2]);
        if (!count || n != 4 + count + p[3] * (stride_ / 4))
            break;
        for (unsigned i = 0; i < count; ++i)
            if (p[4 + i] >= p[3])
                return D3DERR_INVALIDCALL;
        return device_->DrawIndexedPrimitiveUP(D3DPRIMITIVETYPE(p[1]), 0, p[3], p[2], p.data() + 4,
                                               D3DFMT_INDEX32, p.data() + 4 + count, stride_);
    }
    case RD_DRAW:
        if (n >= 4 && stride_ && vertexCount(p[1], p[2]) && n == 3 + vertexCount(p[1], p[2]) * (stride_ / 4))
            return device_->DrawPrimitiveUP(D3DPRIMITIVETYPE(p[1]), p[2], p.data() + 3, stride_);
        break;
    case RD_RENDER:
        if (n == 3 && p[1] <= D3DRS_BLENDOPALPHA)
            return device_->SetRenderState(D3DRENDERSTATETYPE(p[1]), p[2]);
        break;
    case RD_TARGET_CREATE:
    case RD_TARGET:
    case RD_STRETCH:
    case RD_FILL:
        return target(p);
    case RD_PROGRAM_CREATE:
    case RD_PROGRAM_BIND:
    case RD_PROGRAM_FREE:
        return program(p);
    case RD_CONSTANT:
        return constants(p);
    case RD_TARGET_ROWS:
        return targetRows(p);
    case RD_BACK_ROWS:
        return rows(p);
    case RD_GPU_QUERY:
        return gpuQuery(p);
    case RD_QUERY:
        if (n == 6 && p[1] == RD_VALIDATE && p[4] == 4) {
            DWORD passes = 0;
            auto hr = device_->ValidateDevice(&passes);
            p[5] = passes;
            return hr;
        }
        if (n == 7 && p[1] == RD_CLIP_STATUS && p[4] == 8) {
            D3DCLIPSTATUS9 status{};
            auto hr = device_->GetClipStatus(&status);
            p[5] = status.ClipUnion;
            p[6] = status.ClipIntersection;
            return hr;
        }
        if (n >= 2 && p[1] == RD_PROCESS_VERTICES)
            return processVertices(p);
        if (n >= 2 && p[1] == RD_GPU_QUERY)
            return gpuQuery(p);
        if (n >= 2 && p[1] == RD_TARGET_ROWS)
            return targetRows(p);
        if (n >= 2 && p[1] == RD_BACK_ROWS)
            return rows(p);
        if (n >= 2 && p[1] == RD_CONSTANT)
            return constants(p);
        return state(p);
    case RD_GAMMA:
    case RD_MULTIPLY:
    case RD_TRANSFORM:
    case RD_MATERIAL:
    case RD_LIGHT:
    case RD_ENABLE_LIGHT:
    case RD_SCISSOR:
    case RD_CLIP:
        return state(p);
    case RD_VIEWPORT:
        if (n == 7) {
            D3DVIEWPORT9 vp;
            std::memcpy(&vp, p.data() + 1, sizeof(vp));
            return device_->SetViewport(&vp);
        }
        break;
    case RD_STAGE:
        if (n == 4 && p[1] < 8 && p[2] <= D3DTSS_CONSTANT)
            return device_->SetTextureStageState(p[1], D3DTEXTURESTAGESTATETYPE(p[2]), p[3]);
        break;
    case RD_SAMPLER:
#ifdef RSE_WIN32_LAYER
        if(n==4 && p[1]<8) {
            if(p[2]==D3DSAMP_MINFILTER && p[3]==D3DTEXF_LINEAR && maxFilter_>1
               && SUCCEEDED(device_->SetSamplerState(p[1],D3DSAMP_MAXANISOTROPY,maxFilter_))
               && SUCCEEDED(device_->SetSamplerState(p[1],D3DSAMP_MINFILTER,D3DTEXF_ANISOTROPIC))) return S_OK;
            if(p[2]==D3DSAMP_MIPFILTER && p[3]==D3DTEXF_POINT && mipLinear_
               && SUCCEEDED(device_->SetSamplerState(p[1],D3DSAMP_MIPFILTER,D3DTEXF_LINEAR))) return S_OK;
        }
#endif
        if (n == 4 && samplerIndex(p[1]) < samplerCount && p[2] <= D3DSAMP_DMAPOFFSET)
            return device_->SetSamplerState(p[1], D3DSAMPLERSTATETYPE(p[2]), p[3]);
        break;
    case RD_AUTOGEN_CREATE:
    case RD_AUTOGEN_FILTER:
    case RD_AUTOGEN_GENERATE:
        return autoMip(p);
    case RD_MIP_ROWS:
    case RD_MIP_UPLOAD:
    case RD_UPLOAD:
        return upload(p);
    case RD_SHAPE_CREATE:
    case RD_SHAPE_UPLOAD:
        return shape(p);
    case RD_TEXTURE:
        if (n == 3 && samplerIndex(p[1]) < samplerCount && p[2] < shapes_.size() && shapes_[p[2]].bytes) {
            auto &s = shapes_[p[2]];
            if (s.cube)
                return device_->SetTexture(p[1], s.cube.Get());
            return device_->SetTexture(p[1], s.volume.Get());
        }
        if (n == 3 && samplerIndex(p[1]) < samplerCount && p[2] < textures_.size() && (!p[2] || textures_[p[2]]))
            return device_->SetTexture(p[1], textures_[p[2]].Get());
        break;
    case RD_FREE:
        if (n == 2 && p[1] < shapes_.size() && shapes_[p[1]].bytes) {
            allocated_ -= shapes_[p[1]].bytes;
            shapes_[p[1]] = {};
            return D3D_OK;
        }
        if (n == 2 && p[1] < textures_.size() && textures_[p[1]]) {
            D3DSURFACE_DESC desc{};
            if (FAILED(textures_[p[1]]->GetLevelDesc(0, &desc)))
                break;
            rse_texture::Layout layout{};
            if (!layout.init(desc.Width, desc.Height, (desc.Usage & D3DUSAGE_AUTOGENMIPMAP) ? 0 : textures_[p[1]]->GetLevelCount(), desc.Format))
                break;
            allocated_ -= layout.bytes;
            textures_[p[1]].Reset();
            return D3D_OK;
        }
        break;
    }
    return D3DERR_INVALIDCALL;
}
