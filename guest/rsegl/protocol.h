/* Двоичный протокол RSEGL. Смещения измеряются в 32-битных словах.
 * Пакет находится в памяти гостя. Указатели клиента на хост не передаются. */
#pragma once
/* 5658h..5667h принадлежат агенту абсолютной мыши, включая опрос 565Ch. */
#define RGL_PORT 0x5668
#define RGL_MAGIC 0x314c4752u
#define RGL_WORDS (1024u*1024u+64u)
enum RglOperation {
    RGL_OPEN=1, RGL_CLOSE, RGL_PRESENT, RGL_IMAGE, RGL_SUBIMAGE, RGL_ERROR,
    RGL_TEXTURES, RGL_READ,
#define RGL(name, params, args) RGL_##name,
#include "calls.inc"
#undef RGL
    RGL_ACTIVE, RGL_COORD4, RGL_D3D9, RGL_MATRIX,
#define RGL(name, params, args) RGL_##name,
#include "lighting.inc"
#undef RGL
    RGL_STATE,
    RGL_NAMES, RGL_LISTS, RGL_QUERY,
#define RGL(name, params, args) RGL_##name,
#include "objects.inc"
#include "evaluators.inc"
#undef RGL
    RGL_PROPERTIES, RGL_FIELDS, RGL_PIXELS, RGL_CURVES, RGL_SELECTION, RGL_PRIORITIES, RGL_RESIDENT,
    RGL_NEW_CONTEXT, RGL_SHARE_LISTS, RGL_COPY_CONTEXT, RGL_WINDOW_ROWS, RGL_WINDOW_SIZE, RGL_TEXTURE_ROWS
};

// В запросе поле статуса содержит выданный VMM идентификатор. Ноль оставлен
// для старого протокола, прошивки и канала Direct3D.
constexpr unsigned rglContextCount = 8;
constexpr unsigned rglContextTag = 0x52000000u;
