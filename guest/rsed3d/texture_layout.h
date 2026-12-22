// Общая разметка текстур D3D9 для гостевого клиента и хоста.
// Сначала проверяются формат и габариты. Шаги строк выровнены на DWORD.
#pragma once
#include <d3d9.h>

namespace rse_texture {
/// Цветовые форматы, разрешённые для создания поверхности вывода.
inline bool targetFormat(D3DFORMAT format) { return format == D3DFMT_A8R8G8B8 || format == D3DFMT_X8R8G8B8; }
/// Индекс хранится в младшем байте, A8P8 содержит отдельную альфу.
inline bool indexed(D3DFORMAT f) { return f == D3DFMT_P8 || f == D3DFMT_A8P8; }
/// Возвращает размер пикселя или блока 4x4, для неизвестного формата возвращает ноль.
inline unsigned unit(D3DFORMAT format) {
    switch (format) {
    case D3DFMT_A8R8G8B8:
    case D3DFMT_X8R8G8B8:
        return 4;
    case D3DFMT_P8:
        return 1;
    case D3DFMT_A8P8:
    case D3DFMT_R5G6B5:
    case D3DFMT_V8U8:
    case D3DFMT_A1R5G5B5:
    case D3DFMT_A4R4G4B4:
        return 2;
    case D3DFMT_DXT1:
        return 8;
    case D3DFMT_DXT3:
    case D3DFMT_DXT5:
        return 16;
    default:
        return 0;
    }
}

/// Размер уровня в пикселях и байтах относительно начала цепочки.
struct Level {
    unsigned width, height, pitch, rows, offset;
    unsigned bytes() const { return rows * pitch; }
};

/// Объёмные и кубические текстуры передаются несжатыми.
inline bool shapeFormat(D3DFORMAT f) { return targetFormat(f) || f == D3DFMT_R5G6B5; }
constexpr unsigned maxVolume = 128;

constexpr unsigned maxTexture = 2048;
constexpr unsigned maxLevels = 12;
/// Описывает полную или укороченную цепочку mip-уровней до 2048x2048.
struct Layout {
    Level level[maxLevels];
    unsigned count, bytes, block, element;

    /// Для куба каждый уровень содержит шесть граней. У объёма глубина
    /// уменьшается вместе с шириной и высотой, до минимального среза 1x1x1.
    bool shape(unsigned w, unsigned h, unsigned depth, unsigned levels, D3DFORMAT format, bool cube) {
        if (!shapeFormat(format) || !w || !h || !depth || levels > 11)
            return false;
        if (cube ? (w != h || depth != 6 || w > 1024) : (w > maxVolume || h > maxVolume || depth > maxVolume))
            return false;
        block = 1;
        element = unit(format);
        count = bytes = 0;
        for (;;) {
            auto &m = level[count++];
            m = {w, h, (w * element + 3) & ~3u, h, bytes};
            bytes += m.bytes() * depth;
            if (count == levels || (w == 1 && h == 1 && (cube || depth == 1)))
                break;
            if (w > 1)
                w /= 2;
            if (h > 1)
                h /= 2;
            if (!cube && depth > 1)
                depth /= 2;
        }
        return !levels || count == levels;
    }

    /// Ноль в requested запрашивает все уровни до 1x1 включительно.
    bool init(unsigned w, unsigned h, unsigned requested, D3DFORMAT format) {
        element = unit(format);
        block = element >= 8 ? 4 : 1;
        if (!element || !w || !h || w > maxTexture || h > maxTexture || requested > maxLevels || w % block || h % block)
            return false;
        count = bytes = 0;
        for (;;) {
            auto &mip = level[count++];
            mip.width = w;
            mip.height = h;
            mip.offset = bytes;
            mip.pitch = (((w + block - 1) / block) * element + 3) & ~3u;
            mip.rows = (h + block - 1) / block;
            bytes += mip.bytes();
            if (count == requested || (w == 1 && h == 1))
                break;
            if (w > 1)
                w /= 2;
            if (h > 1)
                h /= 2;
        }
        return !requested || requested == count;
    }
};
} // namespace rse_texture
