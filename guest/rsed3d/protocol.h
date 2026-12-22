// Команды Direct3D 9 в очереди RSE. Размеры и смещения заданы в DWORD.
// Пакет содержит одну операцию без указателей и дескрипторов Windows.
#pragma once
#include "../rsegl/protocol.h"

enum RseD3dCommand {
    RD_OPEN,
    RD_CLOSE,
    RD_CLEAR,
    RD_BEGIN,
    RD_END,
    RD_PRESENT,
    RD_FVF,
    RD_DRAW,
    RD_RENDER,
    RD_TRANSFORM,
    RD_VIEWPORT,
    RD_STAGE,
    RD_SAMPLER,
    RD_TEXTURE,
    RD_UPLOAD,
    RD_FREE,
    RD_TEST,
    RD_INDEXED,
    RD_MIP_UPLOAD,
    RD_RESET,
    RD_QUERY,
    RD_MATERIAL,
    RD_LIGHT,
    RD_ENABLE_LIGHT,
    RD_SCISSOR,
    RD_CLIP,
    RD_MULTIPLY,
    RD_PROGRAM_CREATE,
    RD_PROGRAM_BIND,
    RD_PROGRAM_FREE,
    RD_CONSTANT,
    RD_TARGET_CREATE,
    RD_TARGET,
    RD_FILL,
    RD_STRETCH,
    RD_CHECK_MSAA,
    RD_BACK_ROWS,
    RD_BLOCK,
    RD_SHAPE_CREATE,
    RD_SHAPE_UPLOAD,
    RD_GPU_QUERY,
    RD_TARGET_ROWS,
    RD_2D_ROWS,
    RD_2D_PALETTE,
    RD_2D_CLOSE,
    RD_INSTANCED,
    RD_PRESENT_TARGET,
    RD_DEPTH_CREATE,
    RD_DEPTH_SET,
    RD_DEPTH_FREE,
    RD_VALIDATE,
    RD_CLIP_STATUS,
    RD_FRONT_ROWS,
    RD_CURSOR_PRESENT,
    RD_MIP_ROWS,
    RD_2D_CURSOR,
    RD_GAMMA,
    RD_RASTER,
    RD_BATCH,
    RD_SYSTEM_CURSOR,
    RD_PROCESS_VERTICES,
    RD_CHECK_VERTEX_TEXTURE,
    RD_CHECK_CONVERSION,
    RD_CHECK_AUTOGEN,
    RD_AUTOGEN_CREATE,
    RD_AUTOGEN_FILTER,
    RD_AUTOGEN_GENERATE,
    RD_SOFTWARE_VERTEX
};

// Фиксированный конвейер имеет восемь этапов. Программируемые шейдеры
// используют отдельные диапазоны s0..s15 и D3DVERTEXTEXTURESAMPLER0..3.
constexpr unsigned pixelSamplers = 16, vertexSamplers = 4, vertexSamplerBase = 257;
constexpr unsigned samplerCount = pixelSamplers + vertexSamplers;
/// Преобразует идентификатор SDK в индекс массива. samplerCount означает ошибку.
constexpr unsigned samplerIndex(unsigned id) {
    if (id < pixelSamplers) return id;
    return id - vertexSamplerBase < vertexSamplers ? pixelSamplers + id - vertexSamplerBase : samplerCount;
}
/// Возвращает номер SDK для проверенного индекса таблицы привязок.
constexpr unsigned samplerId(unsigned index) {
    return index < pixelSamplers ? index : vertexSamplerBase + index - pixelSamplers;
}

/// Системный курсор хранит XOR в RGB при нулевой альфе.
/// В спрайте Direct3D эти же биты полностью прозрачны.
inline bool systemCursorPacket(unsigned op) {
    return op == RD_SYSTEM_CURSOR || op == RD_2D_CURSOR;
}

// Серия не содержит запросов, вложенных серий и команд управления ресурсами.
constexpr unsigned batchWords = 64 * 1024;
constexpr unsigned batchLimit = 512;
/// Ограничивает набор операций с отложенным результатом внутри сцены.
inline bool batchOperation(unsigned op) {
    return op == RD_DRAW || op == RD_INDEXED || op == RD_RENDER || op == RD_STAGE ||
           op == RD_SAMPLER || op == RD_TRANSFORM || op == RD_TEXTURE || op == RD_MATERIAL ||
           op == RD_LIGHT || op == RD_ENABLE_LIGHT || op == RD_CONSTANT || op == RD_PROGRAM_BIND ||
           op == RD_FVF;
}

/// Слот 0 используется для проверки поддержки без создания объекта HAL.
enum class GpuQueryOp : unsigned { Create, Issue, Free };
// Число повторов ограничено независимо от размера индексного буфера.
// Мелкие текстуры расходуют дескрипторы независимо от бюджета 64 МиБ.
constexpr unsigned textureSlots = 4096;
constexpr unsigned textureExtent = 2048;
#ifdef RSE_WIN32_LAYER
constexpr unsigned screenExtent = 3840;
#else
constexpr unsigned screenExtent = textureExtent;
#endif
// Отдельный идентификатор второй страницы FLIP, вне диапазона текстур.
// RD_PRESENT принимает также координаты левого верхнего угла, ширину,
// высоту и массив ARGB без выравнивания строк.
constexpr unsigned cursorExtent = 64;
constexpr unsigned secondBackBuffer = textureSlots;
constexpr unsigned maxInstances=65535;
constexpr unsigned gpuQueryLimit=128;

/// Идентификатор блока не является адресом COM. Нулевой слот зарезервирован.
enum class BlockOp : unsigned { Begin, End, Create, Apply, Capture, Free };
constexpr unsigned blockLimit = 128;

constexpr unsigned depthSlots=64;
constexpr unsigned noDepth=depthSlots;
constexpr unsigned maxColorTargets = 4;

/// Разрешает только проверяемые HAL режимы с качеством по умолчанию.
inline bool validSamples(unsigned count) {
    return count == 0 || count == 2 || count == 4 || count == 8;
}

/// Возвращает число вершин или ноль для недопустимого примитива.
inline unsigned vertexCount(unsigned type, unsigned count) {
    if (!count || count > 65535)
        return 0;
    switch (type) {
    case 1:
        return count;
    case 2:
        return count * 2;
    case 3:
        return count + 1;
    case 4:
        return count * 3;
    case 5:
    case 6:
        return count + 2;
    default:
        return 0;
    }
}

// XYZ, нормаль, размер точки, два цвета и восемь четырёхмерных координат.
constexpr unsigned maxVertexBytes = 256;
constexpr unsigned maxLights = 8;
constexpr unsigned maxClipPlanes = 6;

/// Проверяет FVF и вычисляет размер всех наборов координат текстур.
inline unsigned vertexBytes(unsigned fvf) {
    const unsigned pos = fvf & 14;
    const unsigned count = (fvf >> 8) & 15;
    if ((pos != 2 && pos != 4) || (fvf & 0xf001u) || count > 8)
        return 0;
    if (pos == 4 && (fvf & 16))
        return 0;
    unsigned size = (pos == 2 ? 12 : 16) + ((fvf & 16) ? 12 : 0) + ((fvf & 32) ? 4 : 0) +
                    ((fvf & 64) ? 4 : 0) + ((fvf & 128) ? 4 : 0);
    unsigned dimensions = fvf >> 16;
    for (unsigned i = 0; i < count; ++i, dimensions >>= 2)
        size += 4 * (1 + (((dimensions & 3) + 1) & 3));
    return dimensions ? 0 : size;
}
