/**
 * Преобразует объявление нескольких потоков D3D9 в один поток для Draw*UP хоста.
 * Проверяет все диапазоны до чтения буферов гостя. Границы и смещения задаются
 * в байтах, нулевой шаг повторяет одну и ту же запись для каждой вершины.
 */
#pragma once
#include "program_layout.h"
#include "protocol.h"
#include <intrin.h>

namespace rse_stream {
constexpr unsigned limit = 16;

/// Доступная часть привязанного буфера после смещения SetStreamSource.
struct Source {
    const BYTE *data;
    unsigned size, step;
};

/// Устанавливает методы частоты потоков D3D9 при создании таблицы устройства.
void initFrequencies();
/// Сбрасывает частоты всех привязок после Reset.
void resetFrequencies();
/// Возвращает признак включённого индексированного инстансинга.
bool instanced();
/// Формирует один пакет с индексами и используемыми записями потоков.
HRESULT drawInstances(D3DPRIMITIVETYPE type,UINT count,INT base,UINT first,UINT total,
                      const BYTE *indices,D3DFORMAT format,const Source *sources);
/// Раскладка потоков в передаваемой вершине. Хост повторно проверяет итоговую декларацию.
struct Layout {
    unsigned bytes[limit];
    unsigned step;

    /// Обнуляет размеры без зависимости от библиотеки CRT в гостевой DLL.
    Layout() : step(0) { __stosd(reinterpret_cast<unsigned long *>(bytes), 0, limit); }

    /// Проверяет упорядоченность и границы, записывает одноэкземплярную декларацию для HAL.
    bool build(const D3DVERTEXELEMENT9 *items, unsigned count, D3DVERTEXELEMENT9 *out) {
        if (!items || !out || count < 2 || count > rse_program::maxElements + 1)
            return false;
        unsigned base = 0;
        for (unsigned i = 0; i + 1 < count; ++i) {
            auto e = items[i];
            if (e.Stream >= limit || (i && e.Stream < items[i - 1].Stream) ||
                e.Type >= sizeof(rse_program::elementSizes) || e.Offset < bytes[e.Stream])
                return false;
            if (i && e.Stream != items[i - 1].Stream)
                base += bytes[items[i - 1].Stream];
            bytes[e.Stream] = e.Offset + rse_program::elementSizes[e.Type];
            if (base + bytes[e.Stream] > maxVertexBytes)
                return false;
            e.Offset = WORD(base + e.Offset);
            e.Stream = 0;
            out[i] = e;
        }
        out[count - 1] = items[count - 1];
        step = rse_program::stride(out, count);
        return step != 0;
    }

    /// Проверяет последнюю вершину каждого источника без умножения непроверенных индексов.
    bool fits(const Source *sources, unsigned first, unsigned count) const {
        if (!step || !count || count > (RGL_WORDS - 10) * 4 / step)
            return false;
        for (unsigned i = 0; i < limit; ++i) {
            if (!bytes[i])
                continue;
            const auto &s = sources[i];
            if (!s.data || bytes[i] > s.size)
                return false;
            if (s.step) {
                const auto last = (s.size - bytes[i]) / s.step;
                if (s.step < bytes[i] || first > last || count - 1 > last - first)
                    return false;
            }
        }
        return true;
    }

    /// После fits копирует только занятые диапазоны из каждого потока в count * step байт.
    void pack(const Source *sources, unsigned first, unsigned count, BYTE *out) const {
        unsigned base = 0;
        for (unsigned i = 0; i < limit; ++i) {
            if (!bytes[i])
                continue;
            const auto &s = sources[i];
            for (unsigned j = 0; j < count; ++j)
                __movsb(out + base + j * step, s.data + (first + j) * s.step, bytes[i]);
            base += bytes[i];
        }
    }
};
} // namespace rse_stream
