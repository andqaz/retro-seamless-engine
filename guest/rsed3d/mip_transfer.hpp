/**
 * Передача уровня текстуры D3D 1–9 в очередь RSE полосами. Подключается
 * после заголовка клиента соответствующей версии с объявлением submit.
 */
#pragma once

/// Загружает строки пикселей или блоков DXT. После частичного успеха
/// resident остаётся установленным, чтобы владелец освободил слот HAL.
inline HRESULT transferMip(unsigned id, unsigned w, unsigned h, unsigned levels, unsigned level,
                           unsigned format, const BYTE *source, unsigned pitch, unsigned height,
                           bool &resident) {
    constexpr unsigned capacity = (RGL_WORDS - 6 - 9) * sizeof(unsigned);
    if (!pitch || pitch > capacity || !height || !source)
        return E_INVALIDARG;
    const unsigned perPacket = capacity / pitch;
    const bool split = height > perPacket;
    for (unsigned row = 0; row < height;) {
        const unsigned rows = height - row < perPacket ? height - row : perPacket;
        const unsigned args[] = {unsigned(split ? RD_MIP_ROWS : RD_MIP_UPLOAD), id, w, h,
                                 levels, level, format, row, rows};
        const auto hr = submit(args, split ? 9 : 7, source + row * pitch, rows * pitch);
        if (FAILED(hr))
            return hr;
        resident = true;
        row += rows;
    }
    return S_OK;
}
