// Фабрика Direct3D9 гостя, режимы адаптера и передача команд через порт RSE.
// Системная библиотека Windows остаётся на месте, модуль загружается локально.
#include "client.hpp"
#include "scene_batch.hpp"
#include "../rsegl/readback.hpp"
#include "streams.hpp"
#include "texture_slots.hpp"

extern "C" {
int _fltused = 0;
}
static SceneBatch batch{};
static unsigned *packet;
static IDirect3D9 api;
static ULONG refs;
static constexpr D3DDISPLAYMODE modes[] = {
    {640, 480, 60, D3DFMT_X8R8G8B8},  {800, 600, 60, D3DFMT_X8R8G8B8},   {1024, 768, 60, D3DFMT_X8R8G8B8},
    {1280, 960, 60, D3DFMT_X8R8G8B8}, {1280, 1024, 60, D3DFMT_X8R8G8B8}, {1920, 1080, 60, D3DFMT_X8R8G8B8}};

unsigned *indexedPayload(unsigned bytes) {
    return packet && bytes <= (RGL_WORDS - 10) * 4 ? packet + 10 : nullptr;
}

BYTE *scanoutRows(unsigned bytes) {
    return packet && bytes <= (RGL_WORDS - 12) * 4 ? reinterpret_cast<BYTE *>(packet + 12) : nullptr;
}

HRESULT submit(const unsigned *args, unsigned count, const void *data, unsigned bytes) {
    if (!packet || !args || !count || count > 32 || bytes % 4 || bytes / 4 > RGL_WORDS - 6 - count || (bytes && !data))
        return D3DERR_INVALIDCALL;
    if (batch.accepts(args, count + bytes / 4, data))
        return batch.append(args, count, data, bytes);
    const HRESULT pending = batch.flush();
    if (FAILED(pending) && args[0] != RD_CLOSE && args[0] != RD_FREE)
        return pending;
    packet[0] = RGL_MAGIC;
    packet[1] = 6 + count + bytes / 4;
    packet[2] = 0;
    packet[4] = RGL_D3D9;
    packet[5] = packet[1] - 6;
    __movsb((BYTE *)(packet + 6), (const BYTE *)args, count * 4);
    if (bytes && data != packet + 6 + count)
        __movsb((BYTE *)(packet + 6 + count), (const BYTE *)data, bytes);
    __outdword(RGL_PORT, (unsigned)packet);
    volatile unsigned *reply = packet;
    const HRESULT result = reply[2] ? HRESULT(reply[3]) : D3DERR_DEVICELOST;
    batch.completed(args, result);
    return result;
}

HRESULT readState(RseD3dCommand key, unsigned slot, unsigned type, void *dest, unsigned size) {
    if (key == RD_BACK_ROWS || key == RD_TARGET_ROWS || key == RD_FRONT_ROWS) {
        if (!packet || !dest || !size || size % 4 || size / 4 > RGL_WORDS - 11)
            return D3DERR_INVALIDCALL;
        const unsigned args[] = {RD_QUERY, unsigned(key), slot, type, size};
        // Область ответа уже выделена в очереди. Отдельный буфер для чтения строк не нужен.
        prepareReadback(packet + 11, size / sizeof(unsigned));
        HRESULT hr = submit(args, 5, packet + 11, size);
        if (SUCCEEDED(hr))
            __movsb(static_cast<BYTE *>(dest), reinterpret_cast<BYTE *>(packet + 11), size);
        return hr;
    }
    if (!dest || !size || size > rse_program::maxConstantBytes || size % 4)
        return D3DERR_INVALIDCALL;
    unsigned args[] = {RD_QUERY, unsigned(key), slot, type, size};
    static const BYTE empty[rse_program::maxConstantBytes]{};
    HRESULT hr = submit(args, 5, empty, size);
    if (hr == S_OK)
        __movsb((BYTE *)dest, (const BYTE *)(packet + 11), size);
    return hr;
}

IDirect3D9 *retainApi() {
    ++refs;
    return &api;
}

HRESULT WINAPI getCaps(IDirect3D9 *, UINT index, D3DDEVTYPE type, D3DCAPS9 *caps) {
    if (index || type != D3DDEVTYPE_HAL || !caps)
        return D3DERR_INVALIDCALL;
    __stosb((BYTE *)caps, 0, sizeof(*caps));
    caps->DeviceType = type;
    caps->Caps |= D3DCAPS_READ_SCANLINE;
    caps->Caps2 |= D3DCAPS2_FULLSCREENGAMMA | D3DCAPS2_CANAUTOGENMIPMAP;
    caps->CursorCaps = D3DCURSORCAPS_COLOR;
    caps->DevCaps = D3DDEVCAPS_HWRASTERIZATION | D3DDEVCAPS_HWTRANSFORMANDLIGHT;
    // Сравнение, смешивание и трафарет выполняются на HAL.
    caps->ZCmpCaps = caps->AlphaCmpCaps = D3DPCMPCAPS_NEVER | D3DPCMPCAPS_LESS | D3DPCMPCAPS_EQUAL |
        D3DPCMPCAPS_LESSEQUAL | D3DPCMPCAPS_GREATER | D3DPCMPCAPS_NOTEQUAL | D3DPCMPCAPS_GREATEREQUAL |
        D3DPCMPCAPS_ALWAYS;
    caps->SrcBlendCaps = caps->DestBlendCaps = D3DPBLENDCAPS_ZERO | D3DPBLENDCAPS_ONE |
        D3DPBLENDCAPS_SRCCOLOR | D3DPBLENDCAPS_INVSRCCOLOR | D3DPBLENDCAPS_SRCALPHA |
        D3DPBLENDCAPS_INVSRCALPHA | D3DPBLENDCAPS_DESTALPHA | D3DPBLENDCAPS_INVDESTALPHA |
        D3DPBLENDCAPS_DESTCOLOR | D3DPBLENDCAPS_INVDESTCOLOR;
    caps->StencilCaps = D3DSTENCILCAPS_KEEP | D3DSTENCILCAPS_ZERO | D3DSTENCILCAPS_REPLACE |
        D3DSTENCILCAPS_INCRSAT | D3DSTENCILCAPS_DECRSAT | D3DSTENCILCAPS_INVERT |
        D3DSTENCILCAPS_INCR | D3DSTENCILCAPS_DECR;
    caps->PrimitiveMiscCaps = D3DPMISCCAPS_CULLNONE | D3DPMISCCAPS_CULLCW | D3DPMISCCAPS_CULLCCW |
        D3DPMISCCAPS_COLORWRITEENABLE;
    caps->ShadeCaps = D3DPSHADECAPS_COLORGOURAUDRGB | D3DPSHADECAPS_ALPHAGOURAUDBLEND |
        D3DPSHADECAPS_SPECULARGOURAUDRGB;
    caps->RasterCaps = D3DPRASTERCAPS_DITHER | D3DPRASTERCAPS_ZTEST | D3DPRASTERCAPS_FOGVERTEX |
        D3DPRASTERCAPS_FOGTABLE;
    caps->MaxTextureWidth = caps->MaxTextureHeight = rse_texture::maxTexture;
    caps->MaxTextureAspectRatio = rse_texture::maxTexture;
    caps->MaxPrimitiveCount = caps->MaxVertexIndex = 65535;
    caps->MaxTextureBlendStages = caps->MaxSimultaneousTextures = 8;
    caps->TextureOpCaps = D3DTEXOPCAPS_DISABLE | D3DTEXOPCAPS_SELECTARG1 | D3DTEXOPCAPS_SELECTARG2 |
                          D3DTEXOPCAPS_MODULATE | D3DTEXOPCAPS_ADD | D3DTEXOPCAPS_BUMPENVMAP |
                          D3DTEXOPCAPS_MODULATE2X | D3DTEXOPCAPS_MODULATE4X | D3DTEXOPCAPS_ADDSIGNED |
                          D3DTEXOPCAPS_SUBTRACT | D3DTEXOPCAPS_BLENDDIFFUSEALPHA | D3DTEXOPCAPS_BLENDTEXTUREALPHA |
                          D3DTEXOPCAPS_BLENDFACTORALPHA | D3DTEXOPCAPS_BLENDCURRENTALPHA | D3DTEXOPCAPS_DOTPRODUCT3;
    caps->TextureCaps = D3DPTEXTURECAPS_ALPHAPALETTE | D3DPTEXTURECAPS_MIPMAP | D3DPTEXTURECAPS_ALPHA | D3DPTEXTURECAPS_CUBEMAP |
                        D3DPTEXTURECAPS_MIPCUBEMAP | D3DPTEXTURECAPS_VOLUMEMAP | D3DPTEXTURECAPS_MIPVOLUMEMAP;
    caps->MaxVolumeExtent = rse_texture::maxVolume;
    caps->TextureFilterCaps = D3DPTFILTERCAPS_MIPFPOINT | D3DPTFILTERCAPS_MIPFLINEAR |
                              D3DPTFILTERCAPS_MINFPOINT | D3DPTFILTERCAPS_MAGFPOINT |
                              D3DPTFILTERCAPS_MINFLINEAR | D3DPTFILTERCAPS_MAGFLINEAR;
    caps->TextureAddressCaps = D3DPTADDRESSCAPS_WRAP | D3DPTADDRESSCAPS_CLAMP;
    caps->VolumeTextureAddressCaps = caps->TextureAddressCaps;
    caps->VolumeTextureFilterCaps = caps->CubeTextureFilterCaps = caps->TextureFilterCaps;
    caps->MaxStreams = rse_stream::limit;
    caps->MaxStreamStride = maxVertexBytes;
    caps->VertexShaderVersion = D3DVS_VERSION(3, 0);
    caps->PixelShaderVersion = D3DPS_VERSION(3, 0);
    caps->VertexTextureFilterCaps = D3DPTFILTERCAPS_MINFPOINT | D3DPTFILTERCAPS_MAGFPOINT;
    caps->MaxVertexShaderConst = 256;
    caps->MaxVertexShader30InstructionSlots = 512;
    caps->MaxPixelShader30InstructionSlots = 512;
    caps->VS20Caps.NumTemps = caps->PS20Caps.NumTemps = 32;
    caps->PS20Caps.NumInstructionSlots = 512;
    caps->PS20Caps.DynamicFlowControlDepth = caps->VS20Caps.DynamicFlowControlDepth = 24;
    caps->PS20Caps.StaticFlowControlDepth = caps->VS20Caps.StaticFlowControlDepth = 4;
    caps->PixelShader1xMaxValue = 8.f;
    caps->MaxActiveLights = maxLights;
    caps->MaxUserClipPlanes = maxClipPlanes;
    caps->RasterCaps |= D3DPRASTERCAPS_SCISSORTEST;
    caps->VertexProcessingCaps =
        D3DVTXPCAPS_DIRECTIONALLIGHTS | D3DVTXPCAPS_POSITIONALLIGHTS | D3DVTXPCAPS_MATERIALSOURCE7;
    caps->NumSimultaneousRTs = maxColorTargets;
    return S_OK;
}

static HRESULT WINAPI identify(IDirect3D9 *, UINT index, DWORD, D3DADAPTER_IDENTIFIER9 *id) {
    if (index || !id)
        return D3DERR_INVALIDCALL;
    __stosb((BYTE *)id, 0, sizeof(*id));
    lstrcpyA(id->Driver, "RSE.DRV");
    lstrcpyA(id->Description, GetPrivateProfileIntA("launch", "geforceName", 0, "C:\\RETRO.INI") == 1
                                  ? "NVIDIA GeForce2 MX"
                                  : "RSE Linear Graphics");
    lstrcpyA(id->DeviceName, "\\\\.\\DISPLAY1");
    id->VendorId = 0x1234;
    id->DeviceId = 0x1111;
    return S_OK;
}

static void initApi() {
    api.lpVtbl = &apiTable;
    apiTable.QueryInterface = [](IDirect3D9 *a, REFIID id, void **out) { return query(a, id, out); };
    apiTable.AddRef = [](IDirect3D9 *) { return ++refs; };
    apiTable.Release = [](IDirect3D9 *) { return refs ? --refs : 0ul; };
    apiTable.GetAdapterCount = [](IDirect3D9 *) { return 1u; };
    apiTable.GetAdapterIdentifier = identify;
    apiTable.GetAdapterModeCount = [](IDirect3D9 *, UINT i, D3DFORMAT f) {
        return !i && f == D3DFMT_X8R8G8B8 ? UINT(_countof(modes)) : 0u;
    };
    apiTable.EnumAdapterModes = [](IDirect3D9 *, UINT i, D3DFORMAT f, UINT n, D3DDISPLAYMODE *m) {
        if (i || !m || n >= _countof(modes) || f != D3DFMT_X8R8G8B8)
            return D3DERR_INVALIDCALL;
        *m = modes[n];
        return S_OK;
    };
    apiTable.GetAdapterDisplayMode = [](IDirect3D9 *, UINT i, D3DDISPLAYMODE *m) {
        if (i || !m)
            return D3DERR_INVALIDCALL;
        *m = {UINT(GetSystemMetrics(SM_CXSCREEN)), UINT(GetSystemMetrics(SM_CYSCREEN)), 60, D3DFMT_X8R8G8B8};
        return S_OK;
    };
    apiTable.CheckDeviceType = [](IDirect3D9 *, UINT i, D3DDEVTYPE t, D3DFORMAT a, D3DFORMAT b, BOOL win) {
        return !i && t == D3DDEVTYPE_HAL && a == D3DFMT_X8R8G8B8 && (b == a || (win && b == D3DFMT_UNKNOWN))
                   ? S_OK
                   : D3DERR_NOTAVAILABLE;
    };
    apiTable.CheckDeviceMultiSampleType = [](IDirect3D9 *, UINT i, D3DDEVTYPE type, D3DFORMAT fmt, BOOL,
                                             D3DMULTISAMPLE_TYPE samples, DWORD *quality) {
        if (quality)
            *quality = 0;
        if (i || type != D3DDEVTYPE_HAL || !validSamples(samples) ||
            (fmt != D3DFMT_X8R8G8B8 && fmt != D3DFMT_D24S8))
            return D3DERR_NOTAVAILABLE;
        HRESULT hr = command(RD_CHECK_MSAA, samples);
        if (SUCCEEDED(hr) && quality)
            *quality = 1;
        return hr;
    };
    apiTable.CheckDepthStencilMatch = [](IDirect3D9 *, UINT i, D3DDEVTYPE t, D3DFORMAT display,
                                         D3DFORMAT target, D3DFORMAT depth) {
        return !i && t == D3DDEVTYPE_HAL && display == D3DFMT_X8R8G8B8 && rse_texture::targetFormat(target) &&
                       (depth == D3DFMT_D24S8 || depth == D3DFMT_D16)
                   ? S_OK
                   : D3DERR_NOTAVAILABLE;
    };
    apiTable.GetAdapterMonitor = [](IDirect3D9 *, UINT i) -> HMONITOR {
        return i ? nullptr : MonitorFromWindow(nullptr, MONITOR_DEFAULTTOPRIMARY);
    };
    apiTable.CheckDeviceFormatConversion = [](IDirect3D9 *, UINT i, D3DDEVTYPE type,
                                               D3DFORMAT src, D3DFORMAT dst) {
        if (i || type != D3DDEVTYPE_HAL || !rse_texture::targetFormat(src) || !rse_texture::targetFormat(dst))
            return D3DERR_NOTAVAILABLE;
        return command(RD_CHECK_CONVERSION, src, dst);
    };
    apiTable.CheckDeviceFormat = [](IDirect3D9 *, UINT i, D3DDEVTYPE t, D3DFORMAT a, DWORD usage,
                                    D3DRESOURCETYPE r, D3DFORMAT f) {
        if (i || t != D3DDEVTYPE_HAL || a != D3DFMT_X8R8G8B8)
            return D3DERR_NOTAVAILABLE;
        if (r == D3DRTYPE_TEXTURE && (usage == D3DUSAGE_AUTOGENMIPMAP ||
            usage == (D3DUSAGE_RENDERTARGET | D3DUSAGE_AUTOGENMIPMAP))) {
            if (rse_texture::targetFormat(f))
                return command(RD_CHECK_AUTOGEN, f, usage);
            if (usage == D3DUSAGE_AUTOGENMIPMAP && rse_texture::unit(f))
                return D3DOK_NOAUTOGEN;
        }
        if (usage == D3DUSAGE_QUERY_VERTEXTEXTURE && r == D3DRTYPE_TEXTURE &&
            rse_texture::unit(f) && !rse_texture::indexed(f))
            return command(RD_CHECK_VERTEX_TEXTURE, f);
        if (!(usage & ~(D3DUSAGE_WRITEONLY | D3DUSAGE_DYNAMIC)) &&
            ((r == D3DRTYPE_VERTEXBUFFER && f == D3DFMT_VERTEXDATA) ||
             (r == D3DRTYPE_INDEXBUFFER && (f == D3DFMT_INDEX16 || f == D3DFMT_INDEX32))))
            return S_OK;
        if ((r == D3DRTYPE_TEXTURE || r == D3DRTYPE_SURFACE) && usage == D3DUSAGE_RENDERTARGET &&
            rse_texture::targetFormat(f))
            return S_OK;
        if ((r == D3DRTYPE_CUBETEXTURE || r == D3DRTYPE_VOLUMETEXTURE) && !usage &&
            rse_texture::shapeFormat(f))
            return S_OK;
        if (r == D3DRTYPE_TEXTURE && (usage == 0 || usage == D3DUSAGE_DYNAMIC) && rse_texture::unit(f))
            return S_OK;
        if (r == D3DRTYPE_SURFACE && usage == D3DUSAGE_DEPTHSTENCIL && (f == D3DFMT_D24S8 || f == D3DFMT_D16))
            return S_OK;
        return D3DERR_NOTAVAILABLE;
    };
    apiTable.GetDeviceCaps = getCaps;
    apiTable.CreateDevice = createDevice;
}

/// Возвращает адаптер при наличии очереди RSE и совместимого ABI D3D9.
extern "C" IDirect3D9 *WINAPI Direct3DCreate9(UINT version) {
    if (version != D3D_SDK_VERSION || __indword(RGL_PORT) != RGL_MAGIC)
        return nullptr;
    if (!packet) {
        packet = (unsigned *)VirtualAlloc(nullptr, RGL_WORDS * 4, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
        if (!packet)
            return nullptr;
        initTables();
        initApi();
        initDevice();
        initPrograms();
        initTextures();
        initGpuQueries();
        initSurfaces();
        initChains();
        initBuffers();
    }
    return retainApi();
}

/// Предоставляет старым интерфейсам тот же транспорт при наличии устройства RSE.
bool acquireLegacy() { return Direct3DCreate9(D3D_SDK_VERSION) != nullptr; }
/// Освобождает ссылку на фабрику версии 9 после закрытия DirectDraw.
void releaseLegacy() { apiTable.Release(&api); }

/// Освобождает очередь при выгрузке даже после аварийного завершения игры.
extern "C" BOOL WINAPI entry(HINSTANCE, DWORD reason, void *) {
    if (reason == DLL_PROCESS_DETACH && packet) {
        resetTexturePalettes();
        closeCursor();
        command(RD_CLOSE);
        batch.release();
        VirtualFree(packet, 0, MEM_RELEASE);
    }
    return TRUE;
}
