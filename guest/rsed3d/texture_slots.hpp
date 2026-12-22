// Общие сведения о текстурах и их поверхностях в однопоточном D3D9-клиенте.
// Слоты привязки переживают Release без циклических ссылок на устройство.
#pragma once
#include "client.hpp"
#include "texture_layout.h"

/// Объект текстуры. Для цели отрисовки данные находятся только в памяти HAL.
struct Texture {
    union {
        IDirect3DTexture9 object;
        IDirect3DCubeTexture9 cube;
        IDirect3DVolumeTexture9 volume;
    };
    D3DRESOURCETYPE type;
    D3DPOOL pool;
    DWORD usage;
    D3DTEXTUREFILTERTYPE autoFilter;
    unsigned pending;
    UINT depth, face, priority, lod;
    ULONG refs;
    rse_texture::Layout layout;
    D3DFORMAT format;
    unsigned lockedLevel, bindings;
    BYTE *data;
    // У 2D-текстур каждый mip блокируется независимо. Для кубов и объёмов
    // сохраняется одиночная блокировка с номером грани и уровня.
    unsigned locked, readOnly;
    bool uploaded, target;
};
extern Texture slots[textureSlots];
/// Восстанавливает цепочку и фильтр после вытеснения. Возвращает ошибку HAL.
HRESULT ensureAutoMip(Texture *t);
/// Подключает методы автоматической генерации к таблице двумерных текстур.
void initAutoMip();
/// Устанавливает четыре метода палитр в таблице общего устройства.
void initTexturePalettes();
/// Освобождает палитры при закрытии устройства и возвращает индекс 0.
void resetTexturePalettes();
/// Переносит уровень индексов в HAL. При ошибке уровень остаётся грязным.
HRESULT uploadIndexed(Texture &texture, unsigned level);
/// Обновляет привязанные текстуры, остальные откладывает до следующего SetTexture.
HRESULT refreshIndexedTextures();
/// Устанавливает команды создания и таблицы кубических и объёмных текстур.
void initShapes();
/// Переносит уровень детализации управляемой текстуры в HAL и возвращает старый индекс.
DWORD setManagedLod(Texture *t, DWORD value);
/// Воссоздаёт куб или объём из доступных уровней в памяти гостя.
HRESULT restoreShape(Texture *t);
/// Получает внутренний объект по адресу собственного интерфейса.
inline Texture *texture(IDirect3DTexture9 *obj) { return reinterpret_cast<Texture *>(obj); }
/// Подключает системные поверхности и обмен пикселями с целями HAL.
void initPlainSurfaces();
/// Проверяет и блокирует область текстуры для копирования без выдачи указателя приложению.
HRESULT lockTextureArea(IDirect3DTexture9 *, UINT, D3DLOCKED_RECT *, const RECT *, DWORD, bool);
/// Проверяет владение целью и возвращает её номер и описание.
bool getOutput(IDirect3DSurface9 *obj, unsigned &id, D3DSURFACE_DESC &desc);
/// Изменяет привязку, освобождая старый объект после снятия последней ссылки.
void bindTexture(Texture *&old, Texture *next);
/// Отсоединяет текущую цель и возвращает устройство к обратному буферу.
void unbindTarget();
