// Устройство фиксированного конвейера D3D9. Обрабатывает состояние сцены,
// вершины в памяти приложения и вывод полного кадра в развёртку RSE.
#include "block_bindings.hpp"
#include "client.hpp"
#include "blocks.hpp"
#include "texture_slots.hpp"
#include "streams.hpp"
static IDirect3DDevice9 device;
static ULONG refs;
static DWORD fvf;
static D3DDEVICE_CREATION_PARAMETERS creation;
static bool scene;
static HWND exclusive;
static bool fullscreen;
static bool resetRequired;
static bool softwareVertex;

// HAL создаётся в смешанном режиме. Ограничения выбранного приложением
// режима соблюдаются клиентом даже при наличии программного пути на хосте.
static HRESULT selectVertexMode(bool software) {
    const auto hr = command(RD_SOFTWARE_VERTEX, unsigned(software));
    if (SUCCEEDED(hr)) softwareVertex = software;
    return hr;
}

// Потеря фокуса происходит внутри Win98. Окно HAL хоста её не видит.
// Пока игра не восстановила ресурсы, нельзя сообщать ей о готовности кадра.
static HRESULT focusStatus() {
    if (exclusive && GetForegroundWindow() != exclusive) {
        resetRequired = true;
        return D3DERR_DEVICELOST;
    }
    return resetRequired ? D3DERR_DEVICENOTRESET : D3D_OK;
}
static HRESULT WINAPI cooperativeLevel(IDirect3DDevice9 *) {
    const auto hr = focusStatus();
    return FAILED(hr) ? hr : command(RD_TEST);
}

void clearFvf() { fvf = 0; }
unsigned currentVertexBytes() { return fvf ? vertexBytes(fvf) : declarationStride(); }

IDirect3DDevice9 *retainDevice() {
    ++refs;
    return &device;
}
static ULONG WINAPI release(IDirect3DDevice9 *) {
    if (refs && --refs == 0) {
        restoreDepth();
        resetTextures();
        resetTexturePalettes();
        resetPrograms();
        resetBuffers();
        invalidateBlocks();
        command(RD_CLOSE);
    }
    return refs;
}
// Применяет ограничения одного адаптера при создании и смене режима.
static HRESULT configure(HWND hwnd, D3DPRESENT_PARAMETERS *pp, bool reset) {
    if (!pp || !validSamples(pp->MultiSampleType) || pp->MultiSampleQuality ||
        (pp->MultiSampleType &&
         (pp->SwapEffect != D3DSWAPEFFECT_DISCARD || (pp->Flags & D3DPRESENTFLAG_LOCKABLE_BACKBUFFER))) ||
        pp->BackBufferCount > 2 ||
        (pp->BackBufferCount == 2 && (pp->SwapEffect != D3DSWAPEFFECT_FLIP || pp->MultiSampleType ||
                                     (pp->Flags & D3DPRESENTFLAG_LOCKABLE_BACKBUFFER))) ||
        (pp->BackBufferFormat != D3DFMT_X8R8G8B8 &&
         !(pp->Windowed && pp->BackBufferFormat == D3DFMT_UNKNOWN)) ||
        (pp->EnableAutoDepthStencil && pp->AutoDepthStencilFormat != D3DFMT_D24S8))
        return D3DERR_NOTAVAILABLE;
    RECT area{};
    if (pp->Windowed && GetClientRect(pp->hDeviceWindow ? pp->hDeviceWindow : hwnd, &area)) {
        if (!pp->BackBufferWidth)
            pp->BackBufferWidth = area.right;
        if (!pp->BackBufferHeight)
            pp->BackBufferHeight = area.bottom;
    }
    if (reset) {
        if (targetsHeld() || blocksHeld() || primaryHeld() || depthHeld())
            return D3DERR_INVALIDCALL;
        auto hr = restoreDepth();
        if (FAILED(hr))
            return hr;
        resetTextures();
    }
    const auto op = reset ? RD_RESET : RD_OPEN;
    HRESULT hr = pp->BackBufferCount == 2
        ? command(op, pp->BackBufferWidth, pp->BackBufferHeight, pp->MultiSampleType, 2u)
        : command(op, pp->BackBufferWidth, pp->BackBufferHeight, pp->MultiSampleType);
    if (FAILED(hr))
        return hr;
    if (!reset)
        command(RD_BATCH);
    else {
        resetTexturePalettes();
        refreshIndexedTextures();
    }
    pp->BackBufferFormat = D3DFMT_X8R8G8B8;
    if (!pp->BackBufferCount)
        pp->BackBufferCount = 1;
    const HWND target = pp->hDeviceWindow ? pp->hDeviceWindow : hwnd;
    fullscreen = !pp->Windowed;
    exclusive = fullscreen ? hwnd : nullptr;
    if (exclusive && target && IsWindow(target) && !IsIconic(target) &&
        (!reset || GetForegroundWindow() == exclusive)) {
        // Виртуальный HAL не меняет окно Win98 сам. Размещаем клиентскую
        // область над панелью задач, иначе щелчок попадает в Explorer.
        POINT origin{};
        if (GetClientRect(target, &area) && ClientToScreen(target, &origin)) {
            RECT bounds{};
            if (GetWindowRect(target, &bounds))
                SetWindowPos(target, HWND_TOP, bounds.left - origin.x, bounds.top - origin.y,
                             bounds.right - bounds.left - area.right + int(pp->BackBufferWidth),
                             bounds.bottom - bounds.top - area.bottom + int(pp->BackBufferHeight),
                             SWP_SHOWWINDOW | (reset ? SWP_NOACTIVATE : 0));
        }
    }
    resetRequired = false;
    resetCursor(target, pp->Windowed != FALSE);
    setPrimaryChain(*pp);
    setBackBuffer(pp->BackBufferWidth, pp->BackBufferHeight, pp->MultiSampleType, pp->Flags, pp->BackBufferCount);
    resetPrograms();
    invalidateBlocks();
    fvf = 0;
    scene = false;
    return S_OK;
}

HRESULT WINAPI createDevice(IDirect3D9 *, UINT index, D3DDEVTYPE type, HWND hwnd, DWORD flags,
                            D3DPRESENT_PARAMETERS *pp, IDirect3DDevice9 **out) {
    if (!out)
        return D3DERR_INVALIDCALL;
    *out = nullptr;
    if (refs || index || type != D3DDEVTYPE_HAL)
        return D3DERR_NOTAVAILABLE;
    constexpr DWORD modes = D3DCREATE_SOFTWARE_VERTEXPROCESSING | D3DCREATE_HARDWARE_VERTEXPROCESSING |
                            D3DCREATE_MIXED_VERTEXPROCESSING;
    const DWORD mode = flags & modes;
    if (mode && (mode & (mode - 1))) return D3DERR_INVALIDCALL;
    HRESULT hr = configure(hwnd, pp, false);
    if (FAILED(hr))
        return hr;
    softwareVertex = false;
    if (mode == D3DCREATE_SOFTWARE_VERTEXPROCESSING && FAILED(hr = selectVertexMode(true))) {
        command(RD_CLOSE);
        return hr;
    }
    creation = {index, type, hwnd, flags};
    *out = retainDevice();
    return S_OK;
}
bool inScene() { return scene; }
void releaseDevice() { release(&device); }
HRESULT drawVertices(D3DPRIMITIVETYPE type, UINT count, const void *vertices, UINT stride) {
    unsigned total = vertexCount(type, count);
    if (!scene || !total || !vertices || !stride || stride != currentVertexBytes())
        return D3DERR_INVALIDCALL;
    unsigned args[] = {RD_DRAW, unsigned(type), count};
    return submit(args, 3, vertices, stride * total);
}
// Индексы копируем в изолированную часть пакета и нормализуем относительно
// первой переданной вершины. На стороне хоста выполняется повторная проверка.
HRESULT drawIndices(D3DPRIMITIVETYPE type, UINT first, UINT total, UINT count, const void *indices,
                    D3DFORMAT format, const void *vertices, UINT stride) {
    const unsigned size = vertexCount(type, count);
    if (!scene || !size || !indices || !vertices || !stride || stride != currentVertexBytes() ||
        (format != D3DFMT_INDEX16 && format != D3DFMT_INDEX32) || !total || total > 65536 ||
        first > 65536 - total || size + total * (stride / 4) > RGL_WORDS - 10)
        return D3DERR_INVALIDCALL;
    // NumVertices может описывать весь общий буфер сцены. В HAL передаём
    // только интервал вершин, на который ссылается эта часть сетки.
    auto *buffer = indexedPayload(size * 4 + total * stride);
    if (!buffer)
        return E_OUTOFMEMORY;
    unsigned low = total, high = 0;
    for (unsigned i = 0; i < size; ++i) {
        const unsigned value = format == D3DFMT_INDEX16 ? static_cast<const WORD *>(indices)[i]
                                                       : static_cast<const DWORD *>(indices)[i];
        const unsigned index = value - first;
        if (index >= total)
            return D3DERR_INVALIDCALL;
        if (index < low) low = index;
        if (index > high) high = index;
        buffer[i] = index;
    }
    if (low)
        for (unsigned i = 0; i < size; ++i)
            buffer[i] -= low;
    const unsigned used = high - low + 1;
    const unsigned bytes = size * 4 + used * stride;
    __movsb((BYTE *)(buffer + size), (const BYTE *)vertices + low * stride, used * stride);
    unsigned args[] = {RD_INDEXED, unsigned(type), count, used};
    return submit(args, 4, buffer, bytes);
}

static HRESULT WINAPI clear(IDirect3DDevice9 *, DWORD count, const D3DRECT *rect, DWORD flags, D3DCOLOR color,
                            float depth, DWORD stencil) {
    if (backLocked() || count > 4096 || (count && !rect))
        return D3DERR_INVALIDCALL;
    union {
        float f;
        unsigned bits;
    } z{depth};
    const unsigned args[]{RD_CLEAR, flags, color, z.bits, stencil};
    return submit(args, 5, rect, count * sizeof(D3DRECT));
}
static HRESULT WINAPI present(IDirect3DDevice9 *, const RECT *src, const RECT *dst, HWND overrideWindow,
                              const RGNDATA *dirty) {
    if (scene || backLocked() || src || dst || overrideWindow || dirty)
        return D3DERR_INVALIDCALL;
    if (FAILED(focusStatus()))
        return D3DERR_DEVICELOST;
    return presentCursor();
}
void initDevice() {
    initCursor();
    initStates();
    initBlocks();
    device.lpVtbl = &deviceTable;
    auto &v = deviceTable;
    v.QueryInterface = [](IDirect3DDevice9 *d, REFIID id, void **out) { return query(d, id, out); };
    v.AddRef = [](IDirect3DDevice9 *) { return ++refs; };
    v.Release = release;
    v.SetSoftwareVertexProcessing = [](IDirect3DDevice9 *, BOOL enabled) {
        if (!(creation.BehaviorFlags & D3DCREATE_MIXED_VERTEXPROCESSING))
            return D3DERR_INVALIDCALL;
        return selectVertexMode(enabled != FALSE);
    };
    v.GetSoftwareVertexProcessing = [](IDirect3DDevice9 *) -> BOOL { return softwareVertex; };
    v.Reset = [](IDirect3DDevice9 *, D3DPRESENT_PARAMETERS *pp) {
        if (scene || !pp)
            return D3DERR_INVALIDCALL;
        HRESULT hr = configure(creation.hFocusWindow, pp, true);
        if (SUCCEEDED(hr)) {
            resetBuffers();
            hr = selectVertexMode((creation.BehaviorFlags & D3DCREATE_SOFTWARE_VERTEXPROCESSING) != 0);
        }
        else if (fullscreen || hr == D3DERR_DEVICELOST || hr == D3DERR_DEVICENOTRESET)
            resetRequired = true;
        return hr;
    };
    v.TestCooperativeLevel = cooperativeLevel;
    v.GetRasterStatus = [](IDirect3DDevice9 *, UINT chain, D3DRASTER_STATUS *out) -> HRESULT {
        return chain || !out ? D3DERR_INVALIDCALL : readState(RD_RASTER, 0, 0, out, sizeof(*out));
    };
    v.SetGammaRamp = [](IDirect3DDevice9 *, UINT chain, DWORD flags, const D3DGAMMARAMP *ramp) {
        if (chain || !fullscreen || !ramp || (flags & ~D3DSGR_CALIBRATE))
            return;
        const unsigned args[]{RD_GAMMA, 0};
        submit(args, 2, ramp, sizeof(*ramp));
    };
    v.GetGammaRamp = [](IDirect3DDevice9 *, UINT chain, D3DGAMMARAMP *out) {
        if (!chain && out)
            readState(RD_GAMMA, 0, 0, out, sizeof(*out));
    };
    v.GetAvailableTextureMem = [](IDirect3DDevice9 *) { return (64u << 20) - resourceBytes; };
    v.GetDeviceCaps = [](IDirect3DDevice9 *, D3DCAPS9 *caps) {
        return getCaps(nullptr, 0, D3DDEVTYPE_HAL, caps);
    };
    v.GetDirect3D = [](IDirect3DDevice9 *, IDirect3D9 **a) {
        if (!a)
            return D3DERR_INVALIDCALL;
        *a = retainApi();
        return S_OK;
    };
    v.GetCreationParameters = [](IDirect3DDevice9 *, D3DDEVICE_CREATION_PARAMETERS *p) {
        if (!p)
            return D3DERR_INVALIDCALL;
        *p = creation;
        return S_OK;
    };
    v.BeginScene = [](IDirect3DDevice9 *) {
        if (scene || backLocked())
            return D3DERR_INVALIDCALL;
        HRESULT hr = command(RD_BEGIN);
        scene = SUCCEEDED(hr);
        return hr;
    };
    v.EndScene = [](IDirect3DDevice9 *) {
        if (!scene)
            return D3DERR_INVALIDCALL;
        HRESULT hr = command(RD_END);
        if (SUCCEEDED(hr))
            scene = false;
        return hr;
    };
    v.ValidateDevice = [](IDirect3DDevice9 *, DWORD *passes) {
        return readState(RD_VALIDATE, 0, 0, passes, sizeof(DWORD));
    };
    v.GetClipStatus = [](IDirect3DDevice9 *, D3DCLIPSTATUS9 *out) {
        return readState(RD_CLIP_STATUS, 0, 0, out, sizeof(*out));
    };
    v.SetClipStatus = [](IDirect3DDevice9 *, const D3DCLIPSTATUS9 *s) {
        return s ? command(RD_CLIP_STATUS, s->ClipUnion, s->ClipIntersection) : D3DERR_INVALIDCALL;
    };
    v.Clear = clear;
    v.Present = present;
    v.SetFVF = [](IDirect3DDevice9 *, DWORD value) {
        if (auto *block = rse_block::recording) {
            if (!vertexBytes(value)) return D3DERR_INVALIDCALL;
            block->format(nullptr, value);
            return S_OK;
        }
        HRESULT hr = command(RD_FVF, value);
        if (SUCCEEDED(hr)) {
            resetDeclaration();
            fvf = value;
        }
        return hr;
    };
    v.GetFVF = [](IDirect3DDevice9 *, DWORD *p) {
        if (!p)
            return D3DERR_INVALIDCALL;
        *p = fvf;
        return S_OK;
    };
    v.DrawPrimitiveUP = [](IDirect3DDevice9 *, D3DPRIMITIVETYPE type, UINT count, const void *data,
                           UINT stride) {
        rse_stream::Layout layout;
        if (!streamLayout(layout) || layout.bytes[0] != layout.step)
            return D3DERR_INVALIDCALL;
        auto hr = drawVertices(type, count, data, stride);
        if (SUCCEEDED(hr))
            resetStream();
        return hr;
    };
    v.DrawIndexedPrimitiveUP = [](IDirect3DDevice9 *, D3DPRIMITIVETYPE type, UINT first, UINT total,
                                  UINT count, const void *indices, D3DFORMAT format, const void *data,
                                  UINT stride) {
        rse_stream::Layout layout;
        if (!streamLayout(layout) || layout.bytes[0] != layout.step || !data || first > 65535 ||
            stride > maxVertexBytes)
            return D3DERR_INVALIDCALL;
        auto hr = drawIndices(type, first, total, count, indices, format, (const BYTE *)data + first * stride,
                              stride);
        if (SUCCEEDED(hr)) {
            resetStream();
            deviceTable.SetIndices(&device, nullptr);
        }
        return hr;
    };
    v.SetRenderState = [](IDirect3DDevice9 *, D3DRENDERSTATETYPE key, DWORD value) {
        return command(RD_RENDER, key, value);
    };
    v.SetTextureStageState = [](IDirect3DDevice9 *, DWORD stage, D3DTEXTURESTAGESTATETYPE key, DWORD value) {
        return command(RD_STAGE, stage, key, value);
    };
    v.SetSamplerState = [](IDirect3DDevice9 *, DWORD sampler, D3DSAMPLERSTATETYPE key, DWORD value) {
        if (samplerIndex(sampler) >= samplerCount) return D3DERR_INVALIDCALL;
        return command(RD_SAMPLER, sampler, key, value);
    };
    v.SetTransform = [](IDirect3DDevice9 *, D3DTRANSFORMSTATETYPE key, const D3DMATRIX *m) {
        unsigned args[] = {RD_TRANSFORM, unsigned(key)};
        return submit(args, 2, m, sizeof(*m));
    };
    v.SetViewport = [](IDirect3DDevice9 *, const D3DVIEWPORT9 *p) {
        unsigned args[] = {RD_VIEWPORT};
        if (!p || !p->Width || !p->Height)
            return D3DERR_INVALIDCALL;
        return submit(args, 1, p, sizeof(*p));
    };
    v.GetViewport = [](IDirect3DDevice9 *, D3DVIEWPORT9 *p) {
        // Apply и смена цели меняют область на HAL без вызова SetViewport клиента.
        return readState(RD_VIEWPORT, 0, 0, p, sizeof(*p));
    };
}
