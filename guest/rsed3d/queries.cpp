/**
 * IDirect3DQuery9 для событий GPU и счётчиков видимых пикселей.
 * Клиент RSE не ждёт завершения GPU внутри GetData. При S_FALSE
 * приёмный буфер вызывающего кода остаётся без изменений.
 */
#include "client.hpp"

namespace {
using Query = IDirect3DQuery9;
struct Slot {
    Query api;
    ULONG refs;
    D3DQUERYTYPE type;
};
Slot slots[gpuQueryLimit];
IDirect3DQuery9Vtbl methods;
Slot *slot(Query *q) { return reinterpret_cast<Slot *>(q); }
unsigned indexOf(Query *q) { return unsigned(slot(q) - slots); }
HRESULT WINAPI create(IDirect3DDevice9 *, D3DQUERYTYPE type, Query **out) {
    if (!out)
        return command(RD_GPU_QUERY, GpuQueryOp::Create, 0, type);
    *out = nullptr;
    for (unsigned i = 1; i < gpuQueryLimit; ++i) {
        if (slots[i].refs)
            continue;
        auto hr = command(RD_GPU_QUERY, GpuQueryOp::Create, i, type);
        if (FAILED(hr))
            return hr;
        slots[i] = {{&methods}, 1, type};
        retainDevice();
        *out = &slots[i].api;
        return S_OK;
    }
    return E_OUTOFMEMORY;
}
} // namespace
void initGpuQueries() {
    deviceTable.CreateQuery = create;
    methods.QueryInterface = [](Query *q, REFIID id, void **out) { return query(q, id, out); };
    methods.AddRef = [](Query *q) { return ++slot(q)->refs; };
    methods.Release = [](Query *q) {
        auto refs = --slot(q)->refs;
        if (!refs) {
            command(RD_GPU_QUERY, GpuQueryOp::Free, indexOf(q), 0);
            releaseDevice();
        }
        return refs;
    };
    methods.GetDevice = [](Query *, IDirect3DDevice9 **out) {
        if (!out)
            return D3DERR_INVALIDCALL;
        *out = retainDevice();
        return S_OK;
    };
    methods.GetType = [](Query *q) { return slot(q)->type; };
    methods.GetDataSize = [](Query *) { return DWORD(sizeof(DWORD)); };
    methods.Issue = [](Query *q, DWORD flags) {
        return command(RD_GPU_QUERY, GpuQueryOp::Issue, indexOf(q), flags);
    };
    methods.GetData = [](Query *q, void *out, DWORD size, DWORD flags) {
        if (out ? size != sizeof(DWORD) : size != 0)
            return D3DERR_INVALIDCALL;
        DWORD result;
        return readState(RD_GPU_QUERY, indexOf(q), flags, out ? out : &result, sizeof(result));
    };
}
