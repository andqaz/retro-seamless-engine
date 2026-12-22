/**
 * Упаковка независимых массивов Direct3D 3/7 в формат FVF транспорта RSE.
 * Временный блок существует только до возврата из render или transformVertices.
 */
#pragma once
#include "legacy7.hpp"

namespace rse7 {
/// Собирает атрибуты с заданным шагом. Нулевой шаг повторяет одну запись.
/// Возвращает ошибку до чтения данных при недопустимой разметке массива.
template<class Submit>
HRESULT withStridedVertices(const D3DDRAWPRIMITIVESTRIDEDDATA *src, DWORD format, DWORD count,
                            Submit submitPacked) {
    const unsigned step = vertexBytes(format);
    if (!src || !step || !count || count > 65536 || count > (RGL_WORDS - 10) * 4 / step)
        return DDERR_INVALIDPARAMS;
    struct Field {
        const BYTE *data;
        DWORD stride, size;
    };
    Field fields[4 + D3DDP_MAXTEXCOORD];
    unsigned used = 0;
    auto add = [&](const D3DDP_PTRSTRIDE &field, unsigned size) {
        const auto base = reinterpret_cast<ULONG_PTR>(field.lpvData);
        if (!base || base > MAXDWORD - (size - 1) ||
            (count > 1 && field.dwStride > (MAXDWORD - base - (size - 1)) / (count - 1)))
            return false;
        fields[used++] = {static_cast<const BYTE *>(field.lpvData), field.dwStride, size};
        return true;
    };
    if (!add(src->position, (format & 14) == D3DFVF_XYZ ? 12 : 16) ||
        ((format & D3DFVF_NORMAL) && !add(src->normal, 12)) ||
        ((format & D3DFVF_DIFFUSE) && !add(src->diffuse, 4)) ||
        ((format & D3DFVF_SPECULAR) && !add(src->specular, 4)))
        return DDERR_INVALIDPARAMS;
    const unsigned textures = (format & D3DFVF_TEXCOUNT_MASK) >> D3DFVF_TEXCOUNT_SHIFT;
    for (unsigned i = 0; i < textures; ++i) {
        const auto dim = (format >> (16 + i * 2)) & 3;
        if (!add(src->textureCoords[i], 4 * (1 + ((dim + 1) & 3))))
            return DDERR_INVALIDPARAMS;
    }
    auto *data = static_cast<BYTE *>(HeapAlloc(GetProcessHeap(), 0, count * step));
    if (!data)
        return E_OUTOFMEMORY;
    auto *out = data;
    for (DWORD i = 0; i < count; ++i) {
        for (unsigned j = 0; j < used; ++j) {
            const auto &field = fields[j];
            __movsb(out, field.data + field.stride * i, field.size);
            out += field.size;
            // В D3DLVERTEX после XYZ зарезервировано слово без отдельного массива.
            if (!j && (format & D3DFVF_RESERVED1)) {
                __stosb(out, 0, 4);
                out += 4;
            }
        }
    }
    const HRESULT hr = submitPacked(data);
    HeapFree(GetProcessHeap(), 0, data);
    return hr;
}
} // namespace rse7
