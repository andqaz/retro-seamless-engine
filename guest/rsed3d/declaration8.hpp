/**
 * Декодирование объявления вершин Direct3D 8 для шейдерного клиента RSE.
 * Переводит STREAM, SKIP, REG и CONST в элементы D3D9 и префикс VS 1.1.
 * Ссылки на входные токены не сохраняются после создания программы.
 */
#pragma once
#include "legacy8.hpp"
#include "program_layout.h"

namespace legacy8 {
constexpr unsigned maxTokens = 512;

/// Одно объявление на время вызова CreateVertexShader.
struct Declaration {
    D3DVERTEXELEMENT9 elements[17];
    DWORD dcl[48];
    // Каждый регистр занимает четыре слова. Ссылки действуют только при CreateVertexShader.
    const DWORD *constants[96];
    unsigned count = 0, definitions = 0;

    /// Проверяет потоки и константы до выделения ресурсов. Возвращает длину с END либо ноль.
    unsigned parse(const DWORD *tokens) {
        constexpr BYTE usages[] = {D3DDECLUSAGE_POSITION, D3DDECLUSAGE_BLENDWEIGHT, D3DDECLUSAGE_BLENDINDICES,
                                   D3DDECLUSAGE_NORMAL,   D3DDECLUSAGE_PSIZE,       D3DDECLUSAGE_COLOR,
                                   D3DDECLUSAGE_COLOR};
        __stosb(reinterpret_cast<BYTE *>(constants), 0, sizeof(constants));
        unsigned stream = 16, offset = 0, mask = 0;
        for (unsigned n = 0; n < maxTokens; ++n) {
            const DWORD word = tokens[n];
            if (word == 0xffffffff) {
                elements[count] = D3DDECL_END();
                return count ? n + 1 : 0;
            }
            if (!word)
                continue;
            if ((word & 0xfffffff0) == 0x20000000) {
                stream = word & 15;
                offset = 0;
                continue;
            }
            // D3DVSD_CONST содержит массив float4. Любой битовый шаблон внутри
            // массива является данными, в том числе значение токена END.
            if ((word & 0xe1ffff80u) == 0x80000000u) {
                const unsigned start = word & 127, size = (word >> 25) & 15;
                if (!size || start + size > _countof(constants) || size * 4 >= maxTokens - n - 1)
                    return 0;
                for (unsigned i = 0; i < size; ++i) {
                    auto &slot = constants[start + i];
                    if (!slot) ++definitions;
                    slot = tokens + n + 1 + i * 4;
                }
                n += size * 4;
                continue;
            }
            if (stream >= 16)
                return 0;
            const unsigned type = (word >> 16) & 15;
            if ((word & 0xfff0ffff) == 0x50000000) {
                offset += type * 4;
                continue;
            }
            const unsigned reg = word & 31;
            if ((word & 0xfff0ffe0) != 0x40000000 || reg >= 16 || type > 7 || (mask & (1u << reg)) ||
                offset + rse_program::elementSizes[type] > maxVertexBytes)
                return 0;
            mask |= 1u << reg;
            const BYTE usage =
                reg < 7 ? usages[reg] : BYTE(reg == 15 ? D3DDECLUSAGE_POSITION : D3DDECLUSAGE_TEXCOORD);
            const BYTE index = BYTE(reg == 6 || reg == 15 ? 1 : reg < 7 ? 0 : reg - 7);
            elements[count] = {WORD(stream), WORD(offset), BYTE(type), 0, usage, index};
            // VS 1.1 версии 9 ожидает семантику каждого входного регистра внутри кода.
            dcl[3 * count] = D3DSIO_DCL;
            dcl[3 * count + 1] = 0x80000000u | (DWORD(index) << 16) | usage;
            dcl[3 * count + 2] = 0x900f0000u | reg;
            ++count;
            offset += rse_program::elementSizes[type];
        }
        return 0;
    }

    /// Формирует префикс VS 1.1. Локальные DEF не меняют глобальные регистры других программ.
    void emit(DWORD *out) const {
        __movsd(out, dcl, count * 3);
        out += count * 3;
        for (unsigned slot = 0; slot < _countof(constants); ++slot) {
            if (!constants[slot]) continue;
            *out++ = D3DSIO_DEF;
            *out++ = 0xa00f0000u | slot; // cN.xyzw
            __movsd(out, constants[slot], 4);
            out += 4;
        }
    }
};
} // namespace legacy8
