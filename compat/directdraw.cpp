/**
 * Локальный адаптер DirectDraw 7. Отслеживает только вывод на первичную
 * поверхность. Копирование текстур и внеэкранных буферов не ограничивается.
 */
#define CINTERFACE
#include "frame_clock.hpp"
#include <ddraw.h>
#pragma comment(linker,"/export:DirectDrawCreateEx=_createDraw@16")
#pragma comment(linker,"/export:DirectDrawEnumerateA=_enumerate@8")
// Связь D3DIM700 с системным DirectDraw. Сигнатуры внутренних вызовов
// принадлежат Windows, поэтому передаём управление с исходным стеком.
#define DD_SHARED(X) X(AcquireDDThreadLock) X(ReleaseDDThreadLock) X(DDInternalUnlock) \
    X(DDInternalLock) X(D3DParseUnknownCommand) X(CompleteCreateSysmemSurface)
#define DECLARE_DD(name) static FARPROC entry_##name; \
    __pragma(comment(linker,"/export:" #name "=_system_" #name)) \
    extern "C" __declspec(naked) void system_##name() { __asm jmp dword ptr [entry_##name] }
DD_SHARED(DECLARE_DD)
namespace {
IDirectDraw7Vtbl draw{};
IDirectDrawSurface7Vtbl primary{};
const IDirectDraw7Vtbl *original{};
const IDirectDrawSurface7Vtbl *surface{};

#include "desktop7.hpp"
bool desktopMode{};
HMODULE library() {
    static auto module = []() -> HMODULE {
        auto m = rse::systemModule(L"ddraw.dll");
        if (!m) return nullptr;
#define LOAD_DD(name) entry_##name = GetProcAddress(m,#name); if (!entry_##name) return nullptr;
        DD_SHARED(LOAD_DD)
        return m;
    }();
    return module;
}
HRESULT WINAPI flip(IDirectDrawSurface7 *s, IDirectDrawSurface7 *target, DWORD flags) {
    rse::clock().wait();
    const auto result = surface->Flip(s,target,flags);
    if (SUCCEEDED(result)) rse::clock().finish();
    return result;
}
HRESULT WINAPI createSurface(IDirectDraw7 *d, DDSURFACEDESC2 *desc, IDirectDrawSurface7 **out, IUnknown *outer) {
    const bool custom = desktopMode && desc && out && !outer && (desc->ddsCaps.dwCaps & DDSCAPS_PRIMARYSURFACE);
    if (custom) *out=nullptr;
    const auto result = custom ? desktop7::allocate(d,out) : original->CreateSurface(d,desc,out,outer);
    if (custom) rse::mode("Desktop target",desktop7::width,desktop7::height,result);
    if (SUCCEEDED(result) && desc && (desc->ddsCaps.dwCaps & DDSCAPS_PRIMARYSURFACE)) {
        if (!surface) {
            surface = (*out)->lpVtbl;
            primary = *surface;
            primary.Flip = flip;
            if (custom) {
                primary.Flip = desktop7::show;
                primary.GetAttachedSurface = desktop7::attached;
                primary.Release = desktop7::release;
            }
        }
        if ((*out)->lpVtbl == surface) (*out)->lpVtbl = &primary;
        DDSURFACEDESC2 actual{};
        actual.dwSize = sizeof(actual);
        if (SUCCEEDED(surface->GetSurfaceDesc(*out,&actual)))
            rse::mode("DD7", actual.dwWidth, actual.dwHeight, result);
    }
    return result;
}
}
/// Перечисляет адаптеры без подмены их возможностей.
extern "C" HRESULT WINAPI enumerate(LPDDENUMCALLBACKA cb, LPVOID user) {
    auto real = reinterpret_cast<decltype(&enumerate)>(GetProcAddress(library(),"DirectDrawEnumerateA"));
    return real && real != enumerate ? real(cb,user) : DDERR_UNSUPPORTED;
}
/// Подключает таблицу методов только для запрошенного IDirectDraw7.
extern "C" HRESULT WINAPI createDraw(GUID *guid, void **out, REFIID id, IUnknown *outer) {
    auto real = reinterpret_cast<decltype(&createDraw)>(GetProcAddress(library(),"DirectDrawCreateEx"));
    if (!real || real == createDraw) return DDERR_UNSUPPORTED;
    auto hr = real(guid,out,id,outer);
    rse::mode("DirectDrawCreateEx",0,0,hr);
    if (SUCCEEDED(hr) && id == IID_IDirectDraw7) {
        auto *d = static_cast<IDirectDraw7 *>(*out);
        if (!original) {
            original = d->lpVtbl;
            draw = *original;
            draw.CreateSurface = createSurface;
            char flag[8]{};
            desktopMode=GetEnvironmentVariableA("RSE_DESKTOP",flag,sizeof(flag)) && flag[0]=='1';
            if (desktopMode) {
                draw.SetDisplayMode=desktop7::display;
                draw.SetCooperativeLevel=desktop7::cooperative;
            }
        }
        if (d->lpVtbl == original) d->lpVtbl = &draw;
    }
    return hr;
}
