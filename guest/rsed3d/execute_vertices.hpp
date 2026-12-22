/**
 * Сборка геометрии D3D1 из записей PROCESSVERTICES одного execute buffer.
 * Рабочие вершины отделены от входных. Проверка и отрисовка используют одну
 * карту заполненных позиций, чтобы не прочитать пропуски между диапазонами.
 */
#pragma once
#include "legacy7.hpp"

namespace rse7 {
/// Временная память принадлежит буферу команд и повторно используется между кадрами.
struct ExecuteVertices {
    D3DTLVERTEX *work;
    BYTE *valid;
    DWORD capacity, count, format;
    const D3DTLVERTEX *source;
    bool staged;

    /// Начинает проход без изменения исходных вершин и инструкций.
    void reset(const BYTE *data, DWORD size) {
        source = reinterpret_cast<const D3DTLVERTEX *>(data);
        count = size;
        format = D3DFVF_TLVERTEX;
        staged = false;
    }

    /// Освобождает все участки одной аллокации при уничтожении COM-буфера.
    void close() {
        if (work)
            HeapFree(GetProcessHeap(), 0, work);
    }

    // NOCOLOR меняет геометрию и координаты текстуры, сохраняя оба цвета
    // уже обработанной вершины. Незаполненный слот не наследует прошлый кадр.
    struct Colors { DWORD diffuse, specular; };

    HRESULT populate(Device *device, const D3DPROCESSVERTICES &op, DWORD mode) {
        const bool keep = (op.dwFlags & D3DPROCESSVERTICES_NOCOLOR) != 0;
        auto *dest = work + op.wDest;
        const auto *input = source + op.wStart;
        auto *saved = reinterpret_cast<Colors *>(work + capacity);
        if (keep) {
            for (DWORD i = 0; i < op.dwCount; ++i)
                saved[i] = valid[op.wDest + i] ? Colors{dest[i].color, dest[i].specular}
                                                : Colors{0xffffffffu, 0};
        }
        if (mode == D3DPROCESSVERTICES_COPY) {
            __movsb(reinterpret_cast<BYTE *>(dest), reinterpret_cast<const BYTE *>(input),
                    op.dwCount * sizeof(*dest));
        } else {
            const bool lighting = mode == D3DPROCESSVERTICES_TRANSFORMLIGHT;
            const auto hr = transformVertices(device, lighting ? D3DFVF_VERTEX : D3DFVF_LVERTEX,
                reinterpret_cast<const BYTE *>(input), D3DFVF_TLVERTEX,
                reinterpret_cast<BYTE *>(dest), op.dwCount, lighting, 0);
            if (FAILED(hr)) return hr;
        }
        if (keep) {
            for (DWORD i = 0; i < op.dwCount; ++i) {
                dest[i].color = saved[i].diffuse;
                dest[i].specular = saved[i].specular;
            }
        }
        return DD_OK;
    }

    /// Проверяет диапазоны и при исполнении копирует их в адресное пространство назначения.
    HRESULT process(Device *device, const D3DPROCESSVERTICES &op, D3DSTATUS &status, bool run) {
        const DWORD mode = op.dwFlags & D3DPROCESSVERTICES_OPMASK;
        const bool extents = (op.dwFlags & D3DPROCESSVERTICES_UPDATEEXTENTS) != 0;
        if (mode > D3DPROCESSVERTICES_COPY ||
            (op.dwFlags & ~(D3DPROCESSVERTICES_OPMASK | D3DPROCESSVERTICES_UPDATEEXTENTS | D3DPROCESSVERTICES_NOCOLOR)))
            return DDERR_UNSUPPORTED;
        if (op.wStart > count || op.dwCount > count - op.wStart || op.wDest > count ||
            op.dwCount > count - op.wDest)
            return DDERR_INVALIDPARAMS;
        if (!op.dwCount)
            return DD_OK;
        if (!staged) {
            if (capacity < count) {
                auto *memory = HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, count * (sizeof(*work) + sizeof(Colors) + 1));
                if (!memory)
                    return E_OUTOFMEMORY;
                close();
                work = static_cast<D3DTLVERTEX *>(memory);
                valid = reinterpret_cast<BYTE *>(work + count) + count * sizeof(Colors);
                capacity = count;
            }
            // Все операции формируют один набор TL-вершин, независимо от формата входа.
            __stosb(valid, 0, count);
            format = D3DFVF_TLVERTEX;
            staged = true;
        }
        const auto *input = source + op.wStart;
        if (run) {
            const auto hr = populate(device, op, mode);
            if (FAILED(hr)) return hr;
            input = work + op.wDest;
        }
        if (extents && (run || mode == D3DPROCESSVERTICES_COPY)) {
            for (DWORD i = 0; i < op.dwCount; ++i) {
                const auto x = input[i].sx, y = input[i].sy;
                if (!(x >= -2147483648.f && x < 2147483648.f && y >= -2147483648.f && y < 2147483648.f))
                    return DDERR_INVALIDPARAMS;
                const LONG ix = LONG(x), iy = LONG(y);
                const LONG left = ix - (x < float(ix)), top = iy - (y < float(iy));
                const LONG right = ix + (x > float(ix)), bottom = iy + (y > float(iy));
                auto &r = status.drExtent;
                if (!(status.dwFlags & D3DSETSTATUS_EXTENTS)) {
                    r = {left, top, right, bottom};
                    status.dwFlags |= D3DSETSTATUS_EXTENTS;
                } else {
                    r.x1 = min(r.x1, left);
                    r.y1 = min(r.y1, top);
                    r.x2 = max(r.x2, right);
                    r.y2 = max(r.y2, bottom);
                }
            }
        }
        __stosb(valid + op.wDest, 1, op.dwCount);
        return DD_OK;
    }

    /// Проверяет доступность точки или индекса в текущем наборе вершин.
    bool contains(unsigned index) const { return index < count && (!staged || valid[index]); }

    /// Возвращает непрерывный участок после проверки индексов.
    const D3DTLVERTEX *data(unsigned start) const { return (staged ? work : source) + start; }

    /// Передаёт линии или треугольники одной инструкции одним вызовом HAL.
    HRESULT indexed(Device *device, const D3DINSTRUCTION &ins, const BYTE *records, bool run) const {
        const bool triangles = ins.bOpcode == D3DOP_TRIANGLE;
        const unsigned step = triangles ? 3 : 2;
        unsigned first = count, last = 0;
        for (unsigned i = 0; i < ins.wCount; ++i) {
            const auto *idx = reinterpret_cast<const WORD *>(records + i * ins.bSize);
            for (unsigned j = 0; j < step; ++j) {
                if (!contains(idx[j]))
                    return DDERR_INVALIDPARAMS;
                first = min(first, idx[j]);
                last = max(last, idx[j]);
            }
        }
        if (!run || !ins.wCount)
            return DD_OK;
        const unsigned size = ins.wCount * step;
        auto *indices = static_cast<WORD *>(HeapAlloc(GetProcessHeap(), 0, size * sizeof(WORD)));
        if (!indices)
            return E_OUTOFMEMORY;
        for (unsigned i = 0; i < ins.wCount; ++i) {
            const auto *idx = reinterpret_cast<const WORD *>(records + i * ins.bSize);
            for (unsigned j = 0; j < step; ++j)
                indices[i * step + j] = WORD(idx[j] - first);
        }
        auto hr = render(device, triangles ? D3DPT_TRIANGLELIST : D3DPT_LINELIST, format, data(first),
                         last - first + 1, indices, size);
        HeapFree(GetProcessHeap(), 0, indices);
        return hr;
    }
};
} // namespace rse7
