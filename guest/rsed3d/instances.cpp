/**
 * Сборка потоков для аппаратного инстансинга. Индекс базы применяется
 * только к вершинам. Записи экземпляров начинаются с привязанного смещения,
 * возможен один атрибут на несколько последовательных экземпляров.
 */
#include "block_bindings.hpp"
#include "client.hpp"
#include "streams.hpp"

namespace rse_stream {
namespace {
unsigned rates[limit];
HRESULT WINAPI setFrequency(IDirect3DDevice9 *, UINT slot, UINT setting) {
    if (slot >= limit)
        return D3DERR_INVALIDCALL;
    const unsigned flag = slot ? D3DSTREAMSOURCE_INSTANCEDATA : D3DSTREAMSOURCE_INDEXEDDATA;
    const unsigned value = setting == 1 ? 0 : setting ^ flag;
    if (setting != 1 && (!value || value > maxInstances))
        return D3DERR_INVALIDCALL;
    if (auto *block = rse_block::recording) {
        block->rates |= 1u << slot;
        block->streams[slot].frequency = setting;
        return D3D_OK;
    }
    rates[slot] = value;
    return D3D_OK;
}
HRESULT WINAPI getFrequency(IDirect3DDevice9 *, UINT slot, UINT *setting) {
    if (!setting || slot >= limit)
        return D3DERR_INVALIDCALL;
    *setting =
        rates[slot] ? (slot ? D3DSTREAMSOURCE_INSTANCEDATA : D3DSTREAMSOURCE_INDEXEDDATA) | rates[slot] : 1;
    return D3D_OK;
}
} // namespace
void initFrequencies() {
    deviceTable.SetStreamSourceFreq = setFrequency;
    deviceTable.GetStreamSourceFreq = getFrequency;
}
bool instanced() { return rates[0] != 0; }
void resetFrequencies() { __stosd(reinterpret_cast<DWORD *>(rates), 0, limit); }
HRESULT drawInstances(D3DPRIMITIVETYPE type, UINT count, INT base, UINT first, UINT total,
                      const BYTE *indices, D3DFORMAT format, const Source *sources) {
    Layout layout;
    unsigned n = vertexCount(type, count);
    if (!inScene() || !n || !total || total > 65536 || first > 65536 - total || !rates[0] ||
        !declarationStride() || !streamLayout(layout) || !layout.bytes[0])
        return D3DERR_INVALIDCALL;
    const long long start = static_cast<long long>(base) + first;
    if (start < 0)
        return D3DERR_INVALIDCALL;
    unsigned records[limit], offsets[limit], bytes = (limit + n) * 4;
    for (unsigned i = 0; i < limit; ++i) {
        if (!layout.bytes[i])
            continue;
        const auto &src = sources[i];
        const bool instance = i && rates[i];
        const unsigned rows = instance ? 1 + (rates[0] - 1) / rates[i] : total;
        const unsigned begin = instance ? 0 : unsigned(start);
        const unsigned size = layout.bytes[i];
        if (!src.data || size > src.size)
            return D3DERR_INVALIDCALL;
        if (src.step) {
            auto last = (src.size - size) / src.step;
            if (src.step < size || begin > last || rows - 1 > last - begin)
                return D3DERR_INVALIDCALL;
        }
        records[i] = rows;
        offsets[i] = begin * src.step;
        bytes += rows * size;
    }
    if (bytes > (RGL_WORDS - 10) * 4)
        return D3DERR_INVALIDCALL;
    auto *data = static_cast<unsigned *>(HeapAlloc(GetProcessHeap(), 0, bytes));
    if (!data)
        return E_OUTOFMEMORY;
    for (unsigned i = 0; i < limit; ++i)
        data[i] = layout.bytes[i] ? rates[i] : 0;
    for (unsigned i = 0; i < n; ++i) {
        unsigned value = format == D3DFMT_INDEX16 ? reinterpret_cast<const WORD *>(indices)[i]
                                                  : reinterpret_cast<const DWORD *>(indices)[i];
        if (value - first >= total) {
            HeapFree(GetProcessHeap(), 0, data);
            return D3DERR_INVALIDCALL;
        }
        data[limit + i] = value - first;
    }
    auto *dst = reinterpret_cast<BYTE *>(data + limit + n);
    for (unsigned i = 0; i < limit; ++i) {
        if (!layout.bytes[i])
            continue;
        const auto &src = sources[i];
        for (unsigned j = 0; j < records[i]; ++j) {
            __movsb(dst, src.data + offsets[i] + j * src.step, layout.bytes[i]);
            dst += layout.bytes[i];
        }
    }
    unsigned header[] = {RD_INSTANCED, unsigned(type), count, total};
    auto hr = submit(header, 4, data, bytes);
    HeapFree(GetProcessHeap(), 0, data);
    return hr;
}
} // namespace rse_stream