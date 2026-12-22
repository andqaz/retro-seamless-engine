// Формат программ D3D9 и объявлений вершин на границе Win98 и VMM.
// Один и тот же разбор ограничивает размер копии в DLL и проверяет пакет хоста.
#pragma once
#include <d3d9.h>

namespace rse_program {
enum Kind : unsigned { Vertex, Pixel, Declaration };
enum Register : unsigned { VertexF, VertexI, VertexB, PixelF, PixelI, PixelB };
constexpr unsigned slots = 512, maxWords = 16384, maxElements = 64;
constexpr unsigned maxConstantBytes = 256 * 4 * sizeof(float);

/// Вычисляет длину диапазона регистров, не допуская переполнения start + count.
inline unsigned constantBytes(unsigned kind, unsigned start, unsigned count) {
    const unsigned limit = kind == VertexF ? 256 : kind == PixelF ? 224 : 16;
    if (kind > PixelB || start >= limit || !count || count > limit - start)
        return 0;
    return count * ((kind == VertexB || kind == PixelB) ? 4 : 16);
}

/// У SM1 нет поля длины инструкции. Учитывает отличия выборки текстуры в ps_1_4.
inline unsigned legacyOperands(unsigned op, bool ps14) {
    switch (op) {
    case D3DSIO_NOP:
    case D3DSIO_PHASE:
        return 0;
    case D3DSIO_TEXKILL:
    case D3DSIO_TEXDEPTH:
        return 1;
    case D3DSIO_TEXCOORD:
    case D3DSIO_TEX:
        return ps14 ? 2 : 1;
    case D3DSIO_DCL:
    case D3DSIO_MOV:
    case D3DSIO_RCP:
    case D3DSIO_RSQ:
    case D3DSIO_EXP:
    case D3DSIO_LOG:
    case D3DSIO_LIT:
    case D3DSIO_FRC:
    case D3DSIO_EXPP:
    case D3DSIO_LOGP:
    case D3DSIO_TEXBEM:
    case D3DSIO_TEXBEML:
    case D3DSIO_TEXREG2AR:
    case D3DSIO_TEXREG2GB:
    case D3DSIO_TEXREG2RGB:
    case D3DSIO_TEXM3x2PAD:
    case D3DSIO_TEXM3x2TEX:
    case D3DSIO_TEXM3x3PAD:
    case D3DSIO_TEXM3x3TEX:
    case D3DSIO_TEXM3x3VSPEC:
    case D3DSIO_TEXDP3TEX:
    case D3DSIO_TEXM3x2DEPTH:
    case D3DSIO_TEXDP3:
    case D3DSIO_TEXM3x3:
        return 2;
    case D3DSIO_ADD:
    case D3DSIO_SUB:
    case D3DSIO_MUL:
    case D3DSIO_DP3:
    case D3DSIO_DP4:
    case D3DSIO_MIN:
    case D3DSIO_MAX:
    case D3DSIO_SLT:
    case D3DSIO_SGE:
    case D3DSIO_DST:
    case D3DSIO_M4x4:
    case D3DSIO_M4x3:
    case D3DSIO_M3x4:
    case D3DSIO_M3x3:
    case D3DSIO_M3x2:
    case D3DSIO_BEM:
    case D3DSIO_TEXM3x3SPEC:
        return 3;
    case D3DSIO_MAD:
    case D3DSIO_LRP:
    case D3DSIO_CND:
    case D3DSIO_CMP:
        return 4;
    case D3DSIO_DEF:
        return 5;
    default:
        return maxWords;
    }
}

/// Возвращает размер программы до END в DWORD. Данные DEF и комментарии пропускаются целиком.
inline unsigned length(const DWORD *code, unsigned available, unsigned kind) {
    if (!code || available < 2 || available > maxWords || kind > Pixel)
        return 0;
    const DWORD version = code[0];
    if ((version >> 16) != (kind == Vertex ? 0xfffeu : 0xffffu))
        return 0;
    const unsigned model = version & 65535;
    if (model != 0x300 && model != 0x200 && model != 0x201 && model != 0x101 &&
        !(kind == Pixel && model >= 0x102 && model <= 0x104))
        return 0;
    for (unsigned i = 1; i < available;) {
        const DWORD token = code[i++];
        const unsigned op = token & 65535;
        if (token == D3DSIO_END)
            return i;
        if (token & 0x80000000u)
            return 0;
        unsigned count;
        if (op == D3DSIO_COMMENT)
            count = token >> 16;
        else if (model < 0x200)
            count = legacyOperands(op, model == 0x104);
        else {
            if (op > D3DSIO_BREAKP || (op > D3DSIO_DEFI && op < D3DSIO_TEXCOORD) || op == D3DSIO_RESERVED0)
                return 0;
            count = (token >> 24) & 15;
        }
        if (count > available - i)
            return 0;
        i += count;
    }
    return 0;
}

inline constexpr unsigned char elementSizes[]{4, 8, 12, 16, 4, 4, 4, 8, 4, 4, 8, 4, 8, 4, 4, 4, 8};

/// Проверяет упакованный поток очереди и вычисляет минимальный шаг для HAL.
inline unsigned stride(const D3DVERTEXELEMENT9 *elements, unsigned count) {
    if (!elements || count < 2 || count > maxElements + 1)
        return 0;
    unsigned end = 0;
    for (unsigned i = 0; i + 1 < count; ++i) {
        const auto &e = elements[i];
        if (e.Stream || e.Type >= sizeof(elementSizes) || e.Method != D3DDECLMETHOD_DEFAULT ||
            e.Usage > D3DDECLUSAGE_SAMPLE || e.UsageIndex >= 16 || e.Offset < end || e.Offset % 4)
            return 0;
        end = e.Offset + elementSizes[e.Type];
    }
    const auto &last = elements[count - 1];
    return last.Stream == 0xff && last.Type == D3DDECLTYPE_UNUSED && end <= 256 ? end : 0;
}
} // namespace rse_program
