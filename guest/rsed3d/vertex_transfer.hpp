/**
 * Общий транспорт ProcessVertices для Direct3D 1–9. Передаёт упакованные
 * вершины и сохраняет прежние данные назначения до успешного ответа HAL.
 * Подключается после заголовка клиента соответствующей версии SDK.
 */
#pragma once

// Заголовок D3D7 не объявляет коды возврата транспорта D3D8/9.
constexpr HRESULT transferInvalidCall = static_cast<HRESULT>(0x8876086c);
constexpr HRESULT transferDeviceLost = static_cast<HRESULT>(0x88760868);

/// Возвращает ошибку для неполного диапазона или слишком большого пакета.
inline HRESULT transferVertices(const BYTE *src, unsigned stride, BYTE *output, unsigned step,
                                unsigned count, unsigned fvf, unsigned flags, unsigned declaration = 0) {
    if (!src || !output || !count || !step || !stride || step > maxVertexBytes || stride > maxVertexBytes)
        return transferInvalidCall;
    if (count > (RGL_WORDS - 12) * 4 / (stride + step))
        return transferInvalidCall;
    const unsigned bytes = count * (stride + step);
    auto *payload = scanoutRows(bytes);
    if (!payload)
        return transferDeviceLost;
    // До отправки сохраняем оба диапазона, в том числе при совпадении VB.
    __movsb(payload,src,count * stride);
    __movsb(payload + count * stride,output,count * step);
    const unsigned args[]{RD_QUERY, RD_PROCESS_VERTICES, count, fvf, flags, declaration};
    const auto result = submit(args,6,payload,bytes);
    if (SUCCEEDED(result))
        __movsb(output,payload + count * stride,count * step);
    return result;
}
