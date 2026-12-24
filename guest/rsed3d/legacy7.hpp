/**
 * Общий ABI семейства DirectDraw и Direct3D до DirectX 7 включительно.
 * Сигнатуры берутся из SDK, указатели COM остаются внутри Win98. Каждый
 * интерфейс связан с владельцем, который ведёт единый счётчик ссылок.
 */
#pragma once
#define CINTERFACE
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3d.h>
#include <intrin.h>
#include <type_traits>
#include <utility>
#include "protocol.h"

/// Передаёт системный курсор вместе с 3D-кадром или перед полосами DirectDraw.
HRESULT presentSystemCursor(HWND window, bool standalone);
/// Выделяет место под строки после шести аргументов RD_2D_ROWS до следующего submit.
BYTE *scanoutRows(unsigned bytes);
HRESULT submit(const unsigned *, unsigned, const void * = nullptr, unsigned = 0);
HRESULT readState(RseD3dCommand, unsigned, unsigned, void *, unsigned);
/// Захватывает общую очередь графического клиента до создания первого устройства.
bool acquireLegacy();
/// Освобождает ссылку фабрики, полученную в acquireLegacy.
void releaseLegacy();

namespace rse7 {
template <class... A> HRESULT send(RseD3dCommand op, A... values) {
    unsigned fields[]{unsigned(op), unsigned(values)...};
    return submit(fields, _countof(fields));
}
template <class T> HRESULT write(RseD3dCommand op, unsigned slot, const T *value) {
    const unsigned args[]{unsigned(op), slot};
    return value ? submit(args, 2, value, sizeof(T)) : DDERR_INVALIDPARAMS;
}
template <class T> HRESULT read(RseD3dCommand op, unsigned slot, T *out, unsigned key = 0) {
    return out ? readState(op, slot, key, out, sizeof(T)) : DDERR_INVALIDPARAMS;
}
template <class T>
using Table = std::remove_const_t<std::remove_reference_t<decltype(*((T *)nullptr)->lpVtbl)>>;
template <class T> inline Table<T> table;
template <class T> struct Face {
    T api;
    void *owner;
};
template <class O, class T> O *owner(T *p) { return static_cast<O *>(reinterpret_cast<Face<T> *>(p)->owner); }
template <class T, class O> T *face(Face<T> &slot, O *o) {
    slot.api.lpVtbl = &table<T>;
    slot.owner = o;
    return &slot.api;
}
template <class T, class O> HRESULT expose(Face<T> &slot, O *o, void **out) {
    *out = face(slot, o);
    ++o->refs;
    return S_OK;
}
template <class T> T *allocate() {
    return static_cast<T *>(HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(T)));
}
template <class T> void drop(T *p) {
    if (p && !--p->refs) {
        p->close();
        HeapFree(GetProcessHeap(), 0, p);
    }
}
constexpr GUID unknown{0, 0, 0, {0xc0, 0, 0, 0, 0, 0, 0, 0x46}};

// Только для операций вне заявленных возможностей. Размер стека определяет SDK.
struct Unsupported {
    template <class R, class... A> using Method = R(WINAPI *)(A...);
    template <class R, class... A> operator Method<R, A...>() const {
        static_assert(std::is_same_v<R, HRESULT> || std::is_same_v<R, ULONG>);
        return [](A...) -> R { return static_cast<R>(DDERR_UNSUPPORTED); };
    }
};
template <class T, class O, size_t... I> Table<T> &initialize(std::index_sequence<I...>) {
    auto &v = table<T>;
    v = {((void)I, Unsupported{})...};
    v.QueryInterface = [](T *p, REFIID id, void **out) {
        if (!out)
            return E_POINTER;
        *out = nullptr;
        return owner<O>(p)->query(id, out);
    };
    v.AddRef = [](T *p) { return ++owner<O>(p)->refs; };
    v.Release = [](T *p) {
        auto *o = owner<O>(p);
        ULONG refs = o->refs - 1;
        drop(o);
        return refs;
    };
    return v;
}
template <class T, class O> Table<T> &init() {
    return initialize<T, O>(std::make_index_sequence<sizeof(Table<T>) / sizeof(void *)>{});
}
struct Device;
struct Surface;
/// Создаёт объект отсечения через фабрику DirectDraw или экспорт DLL.
HRESULT makeClipper(DWORD, IDirectDrawClipper **, IUnknown *);
/// Удерживает новую ссылку до освобождения прежней. nullptr снимает привязку.
HRESULT attachClipper(Surface *, IDirectDrawClipper *);
/// Возвращает снимок до обновления области или nullptr при отсутствии объекта.
HRESULT clipList(Surface *, const RGNDATA **);
struct View;
/// Один слой автономного вывода. Поверхности снимают привязку при Release.
struct Overlay {
    Surface *source;
    RECT from, to;
    DWORD flags;
    DDCOLORKEY skip, accept;
    unsigned weight;
};
struct Draw {
    ULONG refs;
    Face<IDirectDraw> dd;
    Face<IDirectDraw2> dd2;
    Face<IDirectDraw4> dd4;
    Face<IDirectDraw7> dd7;
    Face<IDirect3D> api;
    Face<IDirect3D2> api2;
    Face<IDirect3D3> api3;
    Face<IDirect3D7> api7;
    DWORD width, height, bits;
    HWND window;
    Surface *primary;
    Overlay overlay;
    HRESULT query(REFIID, void **);
    void close();
};
struct Palette {
    ULONG refs;
    Face<IDirectDrawPalette> client;
    Draw *draw;
    DWORD caps;
    PALETTEENTRY colors[256];
    HRESULT query(REFIID, void **);
    void close();
};
struct Surface {
    ULONG refs;
    Face<IDirectDrawSurface> s;
    Face<IDirectDrawSurface2> s2;
    Face<IDirectDrawSurface3> s3;
    Face<IDirectDrawSurface4> s4;
    Face<IDirectDrawSurface7> s7;
    Face<IDirect3DTexture> t;
    Face<IDirect3DTexture2> t2;
    Draw *draw;
    Surface *back, *depth;
    DWORD width, height, caps, pitch, handle;
#ifdef RSE_WIN32_LAYER
    bool scaledTexture;
#endif
    DDPIXELFORMAT format;
    BYTE *data;
    Palette *palette;
    IDirectDrawClipper *clipper;
    HDC dc;
    HBITMAP bitmap;
    HGDIOBJ previous;
    void *dib;
    DWORD keys;
    DDCOLORKEY sourceKey, destKey, overlaySourceKey, overlayDestKey;
    /// Возвращает диапазон только для одного известного типа ключа.
    DDCOLORKEY *colorKey(DWORD mode);
    /// Задаёт диапазон прозрачности источника или разрешённых цветов приёмника.
    HRESULT setKey(DWORD flags, const DDCOLORKEY *value);
    bool locked, dirty, resident, readOnly, refreshOnUnlock;
    HRESULT query(REFIID, void **);
    void close();
};
struct Light;
struct View {
    ULONG refs;
    Face<IDirect3DViewport> v;
    Face<IDirect3DViewport2> v2;
    Face<IDirect3DViewport3> v3;
    D3DVIEWPORT7 area;
    Device *device;
    View *next;
    Light *lights[maxLights];
    DWORD background;
    HRESULT query(REFIID, void **);
    void close();
};
struct Device {
    ULONG refs;
    Face<IDirect3DDevice> dev;
    Face<IDirect3DDevice2> dev2;
    Face<IDirect3DDevice3> dev3;
    Face<IDirect3DDevice7> dev7;
    Surface *target, *textures[8];
    View *views, *view;
    bool scene;
    unsigned fvf;
    BYTE *batch;
    DWORD batchCount, batchFormat, indexCount;
    D3DPRIMITIVETYPE primitive;
    const void *indexed;
    DWORD material;
    D3DMATRIX *matrices[64];
    HRESULT query(REFIID, void **);
    void close();
};
/// Выбирает присоединённое окно и синхронизирует его область и источники света с HAL.
HRESULT selectView(Device *device, View *next);
/// Проверяет, должны ли изменения источника света сразу попасть в HAL.
inline bool currentView(const View *v) { return v && v->device && v->device->view == v; }
extern Device *active;
/// Обрабатывает FVF входа в момент команды с восстановлением освещения HAL.
HRESULT transformVertices(Device *device, DWORD srcFormat, const BYTE *src, DWORD dstFormat,
                          BYTE *dst, DWORD count, bool lighting, DWORD flags);
extern Surface *surfaces[textureSlots];
constexpr DWORD videoBytes = 64u << 20;
/// Возвращает свободную локальную VRAM без учёта буферов в системной памяти.
DWORD availableVideoBytes();
/// Загружает текстуру в HAL, при нехватке места повторяет запрос после вытеснения копий.
HRESULT uploadTexture(Device *device, Surface *texture, unsigned format);
/// Возвращает формат текстуры DirectDraw по индексу перечисления.
DDPIXELFORMAT textureFormat(unsigned index);
constexpr unsigned textureFormatCount = 5;
/// Возвращает формат RGB выбранной глубины для DD и перечисления текстур.
DDPIXELFORMAT rgb(DWORD bits, bool alpha = false);
/// Открывает графическую очередь для указанной поверхности, возвращает нужную версию COM.
HRESULT openDevice(Surface *target, REFIID iid, void **out);
/// Ранние варианты API кодируют тип вершины отдельным перечислением.
inline DWORD format(D3DVERTEXTYPE f) {
    return f == D3DVT_VERTEX     ? D3DFVF_VERTEX
           : f == D3DVT_LVERTEX  ? D3DFVF_LVERTEX
           : f == D3DVT_TLVERTEX ? D3DFVF_TLVERTEX
                                 : 0;
}
inline DWORD format(DWORD f) { return f; }
/// Переводит число вершин или индексов в число примитивов и отправляет геометрию в HAL.
HRESULT render(Device *, D3DPRIMITIVETYPE, DWORD, const void *, DWORD, const WORD *, DWORD);
/// Привязывает загруженную текстуру или снимает привязку слота при nullptr.
HRESULT bind(Device *, DWORD, Surface *);
/// Переводит устаревшие состояния, включая числовые дескрипторы текстур.
HRESULT renderState(Device *, DWORD, DWORD);
/// Применяет область отсечения и сохраняет принятые HAL параметры.
HRESULT setArea(Device *, const D3DVIEWPORT7 *);
/// Переводит номера матриц Win9x в номера состояния D3D9.
unsigned matrixKey(DWORD);
/// Очищает выбранные компоненты буфера вывода.
HRESULT clear(DWORD, DWORD, float, DWORD, DWORD count, const D3DRECT *rects);
/// Устанавливает таблицы материалов и состояний освещения Direct3D 1–3.
void initMaterials();
/// Связывает источники света с видовыми окнами ранних устройств.
void initLights();
/// Применяет или отключает источники при смене активного видового окна.
HRESULT activateLights(View *, bool);
/// Освобождает принадлежащие видовому окну ссылки на источники.
void releaseLights(View *);
/// Применяет состояние освещения или только проверяет его для execute buffer.
HRESULT lightState(Device *, D3DLIGHTSTATETYPE, DWORD, bool apply);
/// Вычисляет цвет очистки из фонового материала, ноль при отсутствии материала.
DWORD backgroundColor(View *);
/// Инициализирует интерфейсы поверхностей и изображения текстур DirectDraw.
void initSurfaces();
/// Заполняет сведения об аппаратном конвейере для выбранного поколения.
HRESULT capabilities(D3DDEVICEDESC7 *);
HRESULT capabilities(D3DDEVICEDESC *, D3DDEVICEDESC *);
/// Создаёт окно отсечения и преобразования координат старого устройства.
HRESULT createView(REFIID, void **);
/// Регистрирует фабрики и перечисление устройств.
void initFactories();
/// Подготавливает таблицы устройств 1, 2, 3 и 7.
void initDevices();
/// Подключает методы блоков состояния D3D7 к таблице устройства.
void connectBlocks();
/// Снимает удерживаемые ссылки при закрытии устройства D3D7.
void closeBlocks();
/// Запоминает уже проверенную привязку и возвращает true в режиме записи.
bool recordTexture(DWORD stage, Surface *surface);
/// Регистрирует вершины версий 3 и 7 и вызовы Begin/End ранних версий.
void initGeometry();
/// Подключает объекты видовых окон, используемые до версии 7.
void initViews();
/// Подключает обработчик буферов команд первого поколения.
void initExecute();
/// Создаёт основную или дополнительную поверхность в пределах бюджета адаптера.
HRESULT makeSurface(Draw *, DWORD, DWORD, DWORD, const DDPIXELFORMAT &, Surface **);
/// Проверяет прямоугольник с исключёнными нижней и правой границами.
bool valid(Surface *, const RECT &);
/// Полная область поверхности в пикселях.
RECT full(Surface *);
/// Копирует или заполняет область с синхронизацией целевого буфера HAL.
HRESULT copy(Surface *, const RECT *, Surface *, const RECT *, DWORD, DDBLTFX *);
/// Создаёт палитру P8 с общей идентичностью COM для всех поколений DirectDraw.
HRESULT makePalette(Draw *, DWORD, PALETTEENTRY *, IDirectDrawPalette **, IUnknown *);
/// Привязывает таблицу к индексированной поверхности и обновляет видимый кадр.
HRESULT attachPalette(Surface *, IDirectDrawPalette *);
/// Возвращает палитру поверхности или унаследованную от переднего буфера.
Palette *effectivePalette(Surface *);
/// Публикует изменённую поверхность и синхронизирует активную цель 3D.
HRESULT changed(Surface *);
/// Меняет видимость и прямоугольники слоя после проверки ключей и формата.
HRESULT updateOverlay(Surface *, const RECT *, Surface *, const RECT *, DWORD, const DDOVERLAYFX *);
/// Перемещает видимый слой без изменения масштаба и ключей.
HRESULT moveOverlay(Surface *, LONG, LONG);
/// Снимает привязку уничтожаемой поверхности и восстанавливает фон.
void detachOverlay(Surface *);
/// Накладывает пересечение слоя с полосой в памяти пакета, не меняя исходный кадр.
void composeOverlay(const Overlay &, Surface *, BYTE *, unsigned, const RECT &);
/// Масштабирует строку с необязательными ключами источника и назначения.
void blitRow(BYTE *, const BYTE *, unsigned, unsigned, unsigned, const DDCOLORKEY *, const DDCOLORKEY *,
             unsigned offset = 0, unsigned scaleWidth = 0, unsigned weight = 255);
/// Меняет местами страницы 2D после успешной публикации заднего буфера.
HRESULT flip(Surface *);
/// Освобождает ресурсы автономного вывода при уничтожении основной поверхности.
void closeScreen(Surface *);
/// Создаёт контекст GDI для заблокированной на время рисования поверхности.
HRESULT acquireDC(Surface *, HDC *);
/// Сохраняет изменения GDI и снимает блокировку.
HRESULT releaseDC(Surface *, HDC, bool save = true);
/// Копирует строки поверхности из буфера GPU или в него с преобразованием RGB565.
HRESULT transfer(Surface *, bool readback);
/// Публикует кадр на экране RSE во время Flip или вывода в primary.
HRESULT present(Surface *);
} // namespace rse7
