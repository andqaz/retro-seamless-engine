/**
 * Таблица IDirect3DDevice8 для x86 Win98. Методы с неизменным ABI
 * отправляются устройству D3D9. Отличия режима, FVF, ресурсов и индексов
 * обрабатываются до передачи команды. Неизвестные дескрипторы отклоняются.
 */
#include "legacy8.hpp"
#include "blocks.hpp"

namespace legacy8 {
using V = IDirect3DDevice9Vtbl;
static HRESULT WINAPI parent(D *d, Proxy<Api> **out) {
    Api *a = nullptr;
    auto hr = deviceTable.GetDirect3D(d->inner, &a);
    return wrap(hr, a, out);
}
static HRESULT WINAPI deviceCaps(D *, void *out) { return caps(0, D3DDEVTYPE_HAL, out); }
static HRESULT WINAPI display(D *d, D3DDISPLAYMODE *out) {
    return deviceTable.GetDisplayMode(d->inner, 0, out);
}
static HRESULT WINAPI reset(D *d, Present *p) {
    if (!p)
        return D3DERR_INVALIDCALL;
    auto params = p->convert();
    auto hr = deviceTable.Reset(d->inner, &params);
    if (SUCCEEDED(hr)) {
        p->update(params);
        resetBase();
        resetHandles();
    }
    return hr;
}
static HRESULT WINAPI discard(D *d, DWORD) { return deviceTable.EvictManagedResources(d->inner); }
// В D3D8 номер 47 задаёт целый ZBIAS. В D3D9 смещение задаётся
// вещественным значением с обратным знаком. Используем шаг глубины D16.
constexpr DWORD zBias8 = 47;
constexpr DWORD maxBias8 = 16;
static DWORD depthBiasBits(DWORD value) {
    union {
        float value;
        DWORD bits;
    } bias{value ? -float(value) / 65536.f : 0.f};
    return bias.bits;
}
// Состояние D3D8 стало отдельным методом устройства в D3D9.
static constexpr DWORD softwareVertex8 = 153;
static HRESULT WINAPI setRender(D *d, DWORD key, DWORD value) {
    if (key == softwareVertex8)
        return deviceTable.SetSoftwareVertexProcessing(d->inner, value != 0);
    if (key != zBias8)
        return deviceTable.SetRenderState(d->inner, D3DRENDERSTATETYPE(key), value);
    if (value > maxBias8)
        return D3DERR_INVALIDCALL;
    return deviceTable.SetRenderState(d->inner, D3DRS_DEPTHBIAS, depthBiasBits(value));
}
static HRESULT WINAPI getRender(D *d, DWORD key, DWORD *out) {
    if (key == softwareVertex8) {
        if (!out) return D3DERR_INVALIDCALL;
        *out = deviceTable.GetSoftwareVertexProcessing(d->inner);
        return S_OK;
    }
    if (key != zBias8)
        return deviceTable.GetRenderState(d->inner, D3DRENDERSTATETYPE(key), out);
    if (!out)
        return D3DERR_INVALIDCALL;
    DWORD bits;
    const auto hr = deviceTable.GetRenderState(d->inner, D3DRS_DEPTHBIAS, &bits);
    if (FAILED(hr))
        return hr;
    // Читаем HAL, чтобы состояние учитывало Reset и ApplyStateBlock.
    for (DWORD i = 0; i <= maxBias8; ++i) {
        if (depthBiasBits(i) == bits) {
            *out = i;
            return S_OK;
        }
    }
    return D3DERR_INVALIDCALL;
}
static HRESULT WINAPI cursor(D *d, UINT x, UINT y, Proxy<Surface> *s) {
    return deviceTable.SetCursorProperties(d->inner, x, y, s ? s->inner : nullptr);
}
static HRESULT WINAPI raster(D *d, D3DRASTER_STATUS *status) {
    return deviceTable.GetRasterStatus(d->inner, 0, status);
}
static void WINAPI gamma(D *d, DWORD flags, const D3DGAMMARAMP *ramp) {
    deviceTable.SetGammaRamp(d->inner, 0, flags, ramp);
}
static void WINAPI readGamma(D *d, D3DGAMMARAMP *ramp) { deviceTable.GetGammaRamp(d->inner, 0, ramp); }
// Форматы и операции вне заявленных caps отклоняются с правильным размером
// стека Win32. Здесь все параметры неподдерживаемых операций занимают DWORD.
template <class... Args> static HRESULT WINAPI unavailable(D *, Args...) { return D3DERR_NOTAVAILABLE; }
#define NO1 (void *)unavailable<DWORD>
#define NO2 (void *)unavailable<DWORD, DWORD>
#define NO3 (void *)unavailable<DWORD, DWORD, DWORD>
#define NO5 (void *)unavailable<DWORD, DWORD, DWORD, DWORD, DWORD>
#define PASS(name) PASS8(V, name)
template <> void *const *methods<Device>() {
    static void *table[] = {
        BASE8(Device), PASS(TestCooperativeLevel), PASS(GetAvailableTextureMem), (void *)discard,
        (void *)parent, (void *)deviceCaps, (void *)display, PASS(GetCreationParameters), (void *)cursor,
        PASS(SetCursorPosition), PASS(ShowCursor), nullptr, (void *)reset, PASS(Present), nullptr, (void *)raster,
        (void *)gamma, (void *)readGamma,
        // 20..33. Ресурсы с преобразованием типа интерфейса подключаются в initResources.
        nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, NO5, nullptr, nullptr, NO2, NO1, nullptr,
        nullptr, NO1, PASS(BeginScene), PASS(EndScene), PASS(Clear), PASS(SetTransform), PASS(GetTransform),
        PASS(MultiplyTransform), PASS(SetViewport), PASS(GetViewport), PASS(SetMaterial), PASS(GetMaterial),
        PASS(SetLight), PASS(GetLight), PASS(LightEnable), PASS(GetLightEnable), PASS(SetClipPlane),
        PASS(GetClipPlane), (void *)setRender, (void *)getRender, PASS(BeginStateBlock), NO1, NO1, NO1,
        NO1, NO2, PASS(SetClipStatus), PASS(GetClipStatus),
        // 60..74. Состояние текстур, палитры и геометрия.
        nullptr, nullptr, nullptr, nullptr, PASS(ValidateDevice), NO3, PASS(SetPaletteEntries),
        PASS(GetPaletteEntries), PASS(SetCurrentTexturePalette), PASS(GetCurrentTexturePalette),
        PASS(DrawPrimitive), nullptr, PASS(DrawPrimitiveUP), PASS(DrawIndexedPrimitiveUP), NO5,
        // 75..96. FVF и регистры имеют прямое представление в версии 9.
        nullptr, nullptr, nullptr, nullptr, PASS(SetVertexShaderConstantF), PASS(GetVertexShaderConstantF),
        nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr,
        PASS(SetPixelShaderConstantF), PASS(GetPixelShaderConstantF), nullptr, PASS(DrawRectPatch),
        PASS(DrawTriPatch), PASS(DeletePatch)};
    static_assert(_countof(table) == 97);
    table[53] = (void *)static_cast<HRESULT(WINAPI *)(D *, DWORD *)>(
        [](D *d, DWORD *out) { return saveBindings(d->inner, 0, out); });
    table[54] = (void *)static_cast<HRESULT(WINAPI *)(D *, DWORD)>(
        [](D *, DWORD h) { return useBlock(BlockOp::Apply, h); });
    table[55] = (void *)static_cast<HRESULT(WINAPI *)(D *, DWORD)>(
        [](D *, DWORD h) { return useBlock(BlockOp::Capture, h); });
    table[56] = (void *)static_cast<HRESULT(WINAPI *)(D *, DWORD)>(
        [](D *, DWORD h) { return useBlock(BlockOp::Free, h); });
    table[57] = (void *)static_cast<HRESULT(WINAPI *)(D *, D3DSTATEBLOCKTYPE, DWORD *)>(
        [](D *d, D3DSTATEBLOCKTYPE t, DWORD *out) { return t ? saveBindings(d->inner, t, out) : D3DERR_INVALIDCALL; });
    initResources(table);
    initBindings(table);
    initShaders(table);
    return table;
}
} // namespace legacy8
