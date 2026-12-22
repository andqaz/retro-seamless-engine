/**
 * Переход от двоичного интерфейса Direct3D 8 к объектам RSE D3D9 в одном процессе.
 * Таблицы Win32 используют stdcall. Обёртка хранит одну ссылку на исходный объект
 * до последнего Release, повторный запрос сохраняет идентичность IUnknown.
 */
#pragma once
#include "client.hpp"
#include <type_traits>

namespace legacy8 {
using Api = IDirect3D9;
using Device = IDirect3DDevice9;
using Texture = IDirect3DTexture9;
using Cube = IDirect3DCubeTexture9;
using Volume = IDirect3DVolumeTexture9;
using Slice = IDirect3DVolume9;
using Chain = IDirect3DSwapChain9;
using Surface = IDirect3DSurface9;
using VB = IDirect3DVertexBuffer9;
using IB = IDirect3DIndexBuffer9;

template <class T> struct Proxy {
    void *const *methods;
    T *inner;
    Proxy *next;
    ULONG refs;
};
template <class T> inline Proxy<T> *head;
template <class T> void *const *methods();
template <class T> inline constexpr GUID iid{};
#define IID8(T, ...)                                                                                         \
    template <> inline constexpr GUID iid<T> { __VA_ARGS__ }
IID8(Api, 0x1dd9e8da, 0x1c77, 0x4d40, {0xb0, 0xcf, 0x98, 0xfe, 0xfd, 0xff, 0x95, 0x12});
IID8(Device, 0x7385e5df, 0x8fe8, 0x41d5, {0x86, 0xb6, 0xd7, 0xb4, 0x85, 0x47, 0xb6, 0xcf});
IID8(Texture, 0xe4cdd575, 0x2866, 0x4f01, {0xb1, 0x2e, 0x7e, 0xec, 0xe1, 0xec, 0x93, 0x58});
IID8(Surface, 0xb96eebca, 0xb326, 0x4ea5, {0x88, 0x2f, 0x2f, 0xf5, 0xba, 0xe0, 0x21, 0xdd});
IID8(VB, 0x8aeeeac7, 0x05f9, 0x44d4, {0xb5, 0x91, 0x00, 0x0b, 0x0d, 0xf1, 0xcb, 0x95});
IID8(IB, 0x0e689c9a, 0x053d, 0x44a0, {0x9d, 0x92, 0xdb, 0x0e, 0x3d, 0x75, 0x0f, 0x86});
IID8(Slice, 0xBD7349F5, 0x14F1, 0x42E4, {0x9C, 0x79, 0x97, 0x23, 0x80, 0xDB, 0x40, 0xC0});
IID8(Cube, 0x3EE5B968, 0x2ACA, 0x4C34, {0x8B, 0xB5, 0x7E, 0x0C, 0x3D, 0x19, 0xB7, 0x50});
IID8(Volume, 0x4B8AAAFA, 0x140F, 0x42BA, {0x91, 0x31, 0x59, 0x7E, 0xAF, 0xAA, 0x2E, 0xAD});
IID8(Chain, 0x928C088B, 0x76B9, 0x4C6B, {0xA5, 0x36, 0xA5, 0x90, 0x85, 0x38, 0x76, 0xCD});
#undef IID8
constexpr GUID resourceId{0x1b36bb7b, 0x09b7, 0x410a, {0xb4, 0x45, 0x7d, 0x14, 0x30, 0xd7, 0xb3, 0x3f}};
constexpr GUID baseTextureId{0xb4211cfa, 0x51b9, 0x4a9f, {0xab, 0x78, 0xdb, 0x99, 0xb2, 0xbb, 0x67, 0x8e}};

/// Принимает ссылку от Create/Get и передаёт владение вызывающему коду версии 8.
template <class T> HRESULT wrap(HRESULT hr, T *inner, Proxy<T> **out) {
    if (out)
        *out = nullptr;
    if (FAILED(hr) || !inner)
        return hr;
    auto *p = head<T>;
    while (p && p->inner != inner)
        p = p->next;
    if (!p && out) {
        p = static_cast<Proxy<T> *>(HeapAlloc(GetProcessHeap(), 0, sizeof(Proxy<T>)));
        if (p) {
            *p = {methods<T>(), inner, head<T>, 1};
            head<T> = *out = p;
            return S_OK;
        }
    }
    inner->lpVtbl->Release(inner);
    if (!out || !p)
        return out ? E_OUTOFMEMORY : D3DERR_INVALIDCALL;
    ++p->refs;
    *out = p;
    return S_OK;
}
template <class T> ULONG WINAPI add(Proxy<T> *p) { return ++p->refs; }
/// Освобождает таблицу шейдеров при последнем Release устройства версии 8.
void releaseHandles(Proxy<Device> *d);
template <class T> ULONG WINAPI release(Proxy<T> *p) {
    if (--p->refs)
        return p->refs;
    auto **link = &head<T>;
    while (*link != p)
        link = &(*link)->next;
    *link = p->next;
    if constexpr (std::is_same_v<T, Device>)
        releaseHandles(p);
    p->inner->lpVtbl->Release(p->inner);
    HeapFree(GetProcessHeap(), 0, p);
    return 0;
}
template <class T> HRESULT WINAPI identity(Proxy<T> *p, REFIID id, void **out) {
    if (!out)
        return E_POINTER;
    *out = nullptr;
    constexpr GUID unknown{0, 0, 0, {0xc0, 0, 0, 0, 0, 0, 0, 0x46}};
    constexpr bool texture =
        std::is_same_v<T, Texture> || std::is_same_v<T, Cube> || std::is_same_v<T, Volume>;
    constexpr bool resource = texture || std::is_same_v<T, VB> || std::is_same_v<T, IB>;
    if (id != unknown && id != iid<T> && !(resource && id == resourceId) && !(texture && id == baseTextureId))
        return E_NOINTERFACE;
    add(p);
    *out = p;
    return S_OK;
}

// Метод с неизменёнными аргументами получает объект 9 вместо внешнего this.
// Сигнатура выводится из SDK, поэтому стек stdcall очищается по типам параметров.
template <auto field, class V, class R, class T, class... A>
constexpr auto relay(R (WINAPI *V::*)(T *, A...)) {
    using Fn = R(WINAPI *)(Proxy<T> *, A...);
    return static_cast<Fn>(
        [](Proxy<T> *p, A... args) -> R { return (p->inner->lpVtbl->*field)(p->inner, args...); });
}
#define PASS8(V, name) (void *)relay<&V::name>(&V::name)
#define BASE8(T) (void *)identity<T>, (void *)add<T>, (void *)release<T>

/// Версия 8 не содержит MultiSampleQuality.
struct Present {
    UINT width, height;
    D3DFORMAT format;
    UINT count;
    D3DMULTISAMPLE_TYPE samples;
    D3DSWAPEFFECT swap;
    HWND window;
    BOOL windowed, depth;
    D3DFORMAT depthFormat;
    DWORD flags, rate, interval;
    D3DPRESENT_PARAMETERS convert() const {
        return {width,  height,   format, count,       samples, 0,    swap,
                window, windowed, depth,  depthFormat, flags,   rate, interval};
    }
    void update(const D3DPRESENT_PARAMETERS &p) {
        width = p.BackBufferWidth;
        height = p.BackBufferHeight;
        format = p.BackBufferFormat;
        count = p.BackBufferCount;
    }
};
static_assert(sizeof(Present) == 52);
using D = Proxy<Device>;
/// Базовый индекс версии 8 хранится отдельно от COM-буфера D3D9.
extern UINT baseVertex;
/// Создаёт блок с числовым дескриптором и ссылками внутреннего устройства.
HRESULT saveBindings(Device *d, DWORD type, DWORD *token);
/// Освобождает незакрытые блоки перед последним Release оболочки устройства.
void releaseBindings();
/// Находит номера активных шейдеров после восстановления объектов D3D9.
void syncShaders(Device *d);
/// Переносит общий префикс D3DCAPS8, ограничивая возможности поддерживаемыми шейдерами.
HRESULT caps(UINT adapter, D3DDEVTYPE type, void *out);
/// Сбрасывает смещение индексов после создания и Reset.
void resetBase();
/// Сбрасывает текущие дескрипторы, сохраняя программы при Reset.
void resetHandles();
/// Связывает таблицу Device8 с обработчиками шейдеров.
void initShaders(void **slots);
/// Устанавливает таблицы Device8 после подготовки внутренних интерфейсов D3D9.
void initResources(void **slots);
/// Заполняет привязки VB, IB и операции с текстурами старого устройства.
void initBindings(void **slots);
} // namespace legacy8
