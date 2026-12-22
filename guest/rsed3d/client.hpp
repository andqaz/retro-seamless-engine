// Внутренний ABI библиотеки RSED3D9 для Win98. Гостевые COM-объекты используют
// таблицы Windows SDK и однопоточную очередь с проверкой размера пакета.
#pragma once
#define CINTERFACE
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3d9.h>
#include <intrin.h>
#include "protocol.h"

/// Открывает только внутреннее назначение CopyRects, включая статическую текстуру DEFAULT.
HRESULT lockCopyTarget(IDirect3DSurface9 *, D3DLOCKED_RECT *, const RECT *);
/// Возвращает место после аргументов RD_INDEXED до следующей отправки, либо nullptr при нехватке места.
unsigned *indexedPayload(unsigned bytes);
/// Возвращает проверенную область после шести слов параметров команды RSE.
BYTE *scanoutRows(unsigned bytes);
/// Передаёт операцию и необязательные данные. Ошибки устройства сохраняют HRESULT.
HRESULT submit(const unsigned *args, unsigned count, const void *data = nullptr, unsigned bytes = 0);

template <class... A> HRESULT command(RseD3dCommand code, A... args) {
    const unsigned words[] = {unsigned(code), unsigned(args)...};
    return submit(words, sizeof(words) / 4);
}
/// Инициализирует все слоты COM с корректной сигнатурой stdcall.
void initTables();
extern IDirect3D9Vtbl apiTable;
extern IDirect3DDevice9Vtbl deviceTable;
extern IDirect3DTexture9Vtbl textureTable;
/// Настраивает операции устройства и текстур после проверки версии SDK.
void initDevice();
/// Подключает курсор к таблице устройства и создаёт блокировку для потока ввода.
void initCursor();
/// Освобождает блокировку при выгрузке библиотеки после завершения потоков.
void closeCursor();
/// Сбрасывает изображение и привязывает позицию к новому окну вывода.
void resetCursor(HWND target, bool inWindow);
/// Передаёт кадр и видимый курсор, возвращая результат Present от HAL.
HRESULT presentCursor();
/// Выводит видимый системный курсор Win98 поверх кадра без изменения буфера игры.
HRESULT presentSystemCursor(HWND window, bool standalone = false);
/// Подключает методы освещения, преобразований и чтения состояния устройства.
void initStates();
/// Подключает методы COM программируемого конвейера.
void initPrograms();
/// Проверяет упакованную выходную декларацию, возвращает идентификатор и шаг.
unsigned outputDeclaration(IDirect3DVertexDeclaration9 *layout, unsigned &step);
/// Снимает привязки программ после успешного Reset или закрытия устройства.
void resetPrograms();
/// Отсоединяет объявление при установке FVF.
void resetDeclaration();
/// Возвращает размер вершины для текущего объявления или ноль.
unsigned declarationStride();
namespace rse_stream { struct Layout; }
/// Возвращает раскладку текущего FVF или декларации для чтения привязанных VB.
bool streamLayout(rse_stream::Layout &layout);
/// Размер одной вершины в пакете для текущего формата устройства.
unsigned currentVertexBytes();
/// Обнуляет сохранённый FVF после успешной установки объявления.
void clearFvf();
/// Копирует ответ с хоста только при успешном запросе и проверенном размере.
HRESULT readState(RseD3dCommand key, unsigned slot, unsigned type, void *dest, unsigned size);
/// Устанавливает методы событий и подсчёта видимых пикселей HAL.
void initGpuQueries();
void initTextures();
/// Заполняет таблицу методов поверхности и слота вывода.
void initSurfaces();
/// Настраивает COM-методы глубины и трафарета, включая неявный буфер.
void initDepth();
/// Возвращает исходную поверхность и освобождает снятую привязку.
HRESULT restoreDepth();
/// Проверяет ссылки клиента на ресурсы глубины перед Reset.
bool depthHeld();
/// Синхронизирует описание основной поверхности после смены режима.
void describeDepth(UINT width,UINT height,D3DMULTISAMPLE_TYPE samples);
/// Устанавливает методы цепочек вывода и возвращает их основную конфигурацию после Reset.
void initChains();
/// Обновляет параметры неявной цепочки после успешной настройки устройства.
void setPrimaryChain(const D3DPRESENT_PARAMETERS &p);
/// Проверяет внешние ссылки на основную цепочку перед Reset.
bool primaryHeld();
/// Отсоединяет все текстуры при Reset или финальном закрытии устройства.
void resetTextures();
/// Переопределяет обратный буфер и сохраняет его размер до следующего Reset.
void setBackBuffer(UINT width, UINT height, D3DMULTISAMPLE_TYPE samples, DWORD flags, UINT count);
/// Проверяет доступность основной поверхности перед выводом и началом сцены.
bool backLocked();
/// Проверяет наличие внешних ссылок на ресурсы D3DPOOL_DEFAULT.
bool targetsHeld();
/// Создаёт единственный аппаратный контекст, проверяет параметры экрана.
HRESULT WINAPI createDevice(IDirect3D9 *, UINT, D3DDEVTYPE, HWND, DWORD, D3DPRESENT_PARAMETERS *,
                            IDirect3DDevice9 **);
/// Возвращает ограничения реализованного конвейера без программируемых шейдеров.
HRESULT WINAPI getCaps(IDirect3D9 *, UINT, D3DDEVTYPE, D3DCAPS9 *);
/// Общий бюджет текстур и геометрии в байтах.
extern unsigned resourceBytes;
/// Регистрирует методы работы с буферами потока 0.
void initBuffers();
/// Освобождает привязки после DrawIndexedPrimitiveUP и закрытия устройства.
void resetBuffers();
/// Сбрасывает только источник вершин после DrawPrimitiveUP.
void resetStream();
/// Снимает ссылку ресурса на устройство.
void releaseDevice();
/// Проверяет, что BeginScene был принят и EndScene ещё не выполнен.
bool inScene();
/// Передаёт непрерывный диапазон вершин текущего FVF, проверяя шаг и сцену.
HRESULT drawVertices(D3DPRIMITIVETYPE, UINT, const void *, UINT);
/// Принимает адрес первой используемой вершины и индексы до нормализации.
HRESULT drawIndices(D3DPRIMITIVETYPE, UINT, UINT, UINT, const void *, D3DFORMAT, const void *, UINT);
/// Возвращает интерфейс устройства с увеличением счётчика ссылок.
IDirect3DDevice9 *retainDevice();
/// Возвращает интерфейс адаптера с увеличением счётчика ссылок.
IDirect3D9 *retainApi();

template <class T> HRESULT query(T *object, REFIID id, void **result) {
    if (!result)
        return E_POINTER;
    *result = nullptr;
    constexpr GUID unknown = {0, 0, 0, {0xc0, 0, 0, 0, 0, 0, 0, 0x46}};
    if (id != unknown && id != __uuidof(T))
        return E_NOINTERFACE;
    object->lpVtbl->AddRef(object);
    *result = object;
    return S_OK;
}
