/**
 * Привязки ресурсов в блоках состояния Direct3D 9.
 * Объекты COM остаются в Win98. HAL получает их повторно через обычные
 * методы устройства только при Apply. Бит маски отличает снятие от пропуска.
 */
#pragma once
#include "client.hpp"
#include "streams.hpp"

namespace rse_block {
/// Ресурсы одного блока. Владеет ссылками до повторного Capture или Release.
struct Bindings {
    struct Stream {
        IDirect3DVertexBuffer9 *buffer;
        UINT offset, stride, frequency;
    };
    Stream streams[rse_stream::limit];
    IDirect3DBaseTexture9 *textures[samplerCount];
    IDirect3DIndexBuffer9 *indices;
    IDirect3DVertexDeclaration9 *declaration;
    IDirect3DVertexShader9 *vertex;
    IDirect3DPixelShader9 *pixel;
    DWORD fvf, sources, rates, stages;
    UINT palette, base;
    bool hasIndices, hasFormat, hasVertex, hasPixel, hasPalette;

    /// Задаёт состав стандартного блока. Пользовательский блок заполняют сеттеры.
    void select(DWORD type);
    /// Заменяет только выбранные ссылки, сохраняя маски даже для пустых привязок.
    HRESULT capture(IDirect3DDevice9 *device);
    /// Восстанавливает привязки и возвращает первую ошибку устройства.
    HRESULT apply(IDirect3DDevice9 *device) const;
    /// Освобождает ссылки и очищает все маски.
    void clear();
    /// Заменяет объявление или FVF, которые взаимно исключают друг друга.
    void format(IDirect3DVertexDeclaration9 *value, DWORD code);

    /// При записи берёт ссылку до освобождения предыдущего значения.
    template<class T> static void set(T *&slot, T *value) {
        if (value) value->lpVtbl->AddRef(value);
        if (slot) slot->lpVtbl->Release(slot);
        slot = value;
    }
};

/// Указывает на незавершённый блок только между успешными Begin и End D3D8/9.
extern Bindings *recording;
} // namespace rse_block
