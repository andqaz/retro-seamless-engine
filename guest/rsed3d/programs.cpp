// COM-объекты шейдеров и вершинных деклараций Win98. Хранят локальную
// копию байткода для GetFunction. В VMM передаются только номера слотов.
// Привязанный объект живёт до смены состояния даже после Release приложения.
#include "block_bindings.hpp"
#include "client.hpp"
#include "streams.hpp"

namespace {
using namespace rse_program;
using VS = IDirect3DVertexShader9;
using PS = IDirect3DPixelShader9;
using VD = IDirect3DVertexDeclaration9;
using Device = IDirect3DDevice9;
IDirect3DVertexShader9Vtbl vs;
IDirect3DPixelShader9Vtbl ps;
IDirect3DVertexDeclaration9Vtbl vd;
bool occupied[slots];

template <class T> struct Object {
    T api;
    unsigned id, bytes, step;
    ULONG refs;
    BYTE *data() { return reinterpret_cast<BYTE *>(this + 1); }
};
template <class T> Object<T> *bound;
template <class T> Object<T> *object(T *p) { return reinterpret_cast<Object<T> *>(p); }

template <class T, Kind kind> void collect(Object<T> *p) {
    if (!p || p->refs || bound<T> == p)
        return;
    command(RD_PROGRAM_FREE, kind, p->id);
    occupied[p->id] = false;
    VirtualFree(p, 0, MEM_RELEASE);
}
template <class T, Kind kind> void attach(Object<T> *p) {
    auto *old = bound<T>;
    bound<T> = p;
    collect<T, kind>(old);
}
template <class T, Kind kind, class V>
HRESULT create(const void *data, unsigned bytes, unsigned step, T **out, V *table) {
    if (!out)
        return D3DERR_INVALIDCALL;
    *out = nullptr;
    if (!bytes)
        return D3DERR_INVALIDCALL;
    unsigned id = 1;
    while (id < slots && occupied[id])
        ++id;
    if (id == slots)
        return D3DERR_OUTOFVIDEOMEMORY;
    auto *p = static_cast<Object<T> *>(
        VirtualAlloc(nullptr, sizeof(Object<T>) + bytes, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    if (!p)
        return E_OUTOFMEMORY;
    __movsb(p->data(), static_cast<const BYTE *>(data), bytes);
    const unsigned args[]{RD_PROGRAM_CREATE, kind, id};
    const void *payload = p->data();
    D3DVERTEXELEMENT9 packed[maxElements + 1];
    if constexpr (kind == Declaration) {
        rse_stream::Layout layout;
        if (!layout.build(static_cast<const D3DVERTEXELEMENT9 *>(data), bytes / 8, packed)) {
            VirtualFree(p, 0, MEM_RELEASE);
            return D3DERR_INVALIDCALL;
        }
        step = layout.step;
        // Хост создаёт обычную и многопоточную декларации по исходным смещениям.
    }
    auto hr = submit(args, 3, payload, bytes);
    if (FAILED(hr)) {
        VirtualFree(p, 0, MEM_RELEASE);
        return hr;
    }
    occupied[id] = true;
    p->api.lpVtbl = table;
    p->refs = 1;
    p->id = id;
    p->bytes = bytes;
    p->step = step;
    retainDevice();
    *out = &p->api;
    return S_OK;
}
template <class T> HRESULT copy(T *api, void *data, UINT *size, unsigned unit) {
    if (!size)
        return D3DERR_INVALIDCALL;
    const auto *p = object(api);
    const UINT required = p->bytes / unit;
    if (data && *size < required) {
        *size = required;
        return D3DERR_MOREDATA;
    }
    *size = required;
    if (data)
        __movsb(static_cast<BYTE *>(data), reinterpret_cast<const BYTE *>(p + 1), p->bytes);
    return S_OK;
}
template <class T, Kind kind, class V> void methods(V &table) {
    table.QueryInterface = [](T *p, REFIID id, void **out) { return query(p, id, out); };
    table.GetDevice = [](T *, Device **out) {
        if (!out)
            return D3DERR_INVALIDCALL;
        *out = retainDevice();
        return S_OK;
    };
    table.AddRef = [](T *api) {
        auto *p = object(api);
        if (!p->refs)
            retainDevice();
        return ++p->refs;
    };
    table.Release = [](T *api) {
        auto *p = object(api);
        ULONG refs = --p->refs;
        if (!refs) {
            collect<T, kind>(p);
            releaseDevice();
        }
        return refs;
    };
    if constexpr (kind != Declaration)
        table.GetFunction = [](T *p, void *dst, UINT *bytes) { return copy(p, dst, bytes, 1); };
}
template <class T, Kind kind, class V> HRESULT bind(T *api, V *table) {
    if (api && api->lpVtbl != table)
        return D3DERR_INVALIDCALL;
    if (auto *block = rse_block::recording) {
        if constexpr (kind == Vertex) {
            block->hasVertex = true;
            block->set(block->vertex, api);
        } else if constexpr (kind == Pixel) {
            block->hasPixel = true;
            block->set(block->pixel, api);
        } else {
            block->format(api, 0);
        }
        return S_OK;
    }
    auto *p = object(api);
    HRESULT hr = command(RD_PROGRAM_BIND, kind, p ? p->id : 0);
    if (SUCCEEDED(hr))
        attach<T, kind>(p);
    return hr;
}
template <class T> HRESULT WINAPI current(Device *, T **out) {
    if (!out)
        return D3DERR_INVALIDCALL;
    *out = bound<T> ? &bound<T>->api : nullptr;
    if (*out)
        (*out)->lpVtbl->AddRef(*out);
    return S_OK;
}
template <Register bank, class T>
HRESULT WINAPI writeRegisters(Device *, UINT first, const T *values, UINT count) {
    const unsigned bytes = constantBytes(bank, first, count);
    if (!bytes || !values)
        return D3DERR_INVALIDCALL;
    const unsigned args[]{RD_CONSTANT, bank, first};
    return submit(args, 3, values, bytes);
}
template <Register bank, class T> HRESULT WINAPI readRegisters(Device *, UINT first, T *values, UINT count) {
    return readState(RD_CONSTANT, bank, first, values, constantBytes(bank, first, count));
}
} // namespace

unsigned outputDeclaration(IDirect3DVertexDeclaration9 *layout, unsigned &step) {
    if (!layout || layout->lpVtbl != &vd)
        return 0;
    const auto *elements = reinterpret_cast<const D3DVERTEXELEMENT9 *>(object(layout)->data());
    unsigned offset = 0;
    for (unsigned i=0; i+1 < object(layout)->bytes / sizeof(*elements); ++i) {
        if (elements[i].Stream || elements[i].Offset != offset)
            return 0;
        offset += rse_program::elementSizes[elements[i].Type];
    }
    step = object(layout)->step;
    return object(layout)->id;
}
void resetDeclaration() { attach<VD, Declaration>(nullptr); }
unsigned declarationStride() { return bound<VD> ? bound<VD>->step : 0; }
bool streamLayout(rse_stream::Layout &layout) {
    auto *p = bound<VD>;
    if (!p) {
        layout.step = layout.bytes[0] = currentVertexBytes();
        return layout.step != 0;
    }
    D3DVERTEXELEMENT9 packed[maxElements + 1];
    return layout.build(reinterpret_cast<const D3DVERTEXELEMENT9 *>(p->data()), p->bytes / 8, packed);
}
void resetPrograms() {
    resetDeclaration();
    attach<VS, Vertex>(nullptr);
    attach<PS, Pixel>(nullptr);
}

void initPrograms() {
    methods<VS, Vertex>(vs);
    methods<PS, Pixel>(ps);
    methods<VD, Declaration>(vd);
    vd.GetDeclaration = [](VD *p, D3DVERTEXELEMENT9 *items, UINT *count) {
        return copy(p, items, count, sizeof(D3DVERTEXELEMENT9));
    };
    auto &v = deviceTable;
    v.CreateVertexShader = [](Device *, const DWORD *code, VS **out) {
        return create<VS, Vertex>(code, 4 * length(code, maxWords, Vertex), 0, out, &vs);
    };
    v.CreatePixelShader = [](Device *, const DWORD *code, PS **out) {
        return create<PS, Pixel>(code, 4 * length(code, maxWords, Pixel), 0, out, &ps);
    };
    v.CreateVertexDeclaration = [](Device *, const D3DVERTEXELEMENT9 *items, VD **out) {
        unsigned count = 0;
        if (items)
            while (count <= maxElements && items[count].Stream != 0xff)
                ++count;
        return create<VD, Declaration>(items, items && count <= maxElements ? (count + 1) * 8 : 0,
                                       0, out, &vd);
    };
    v.SetVertexShader = [](Device *, VS *p) { return bind<VS, Vertex>(p, &vs); };
    v.SetPixelShader = [](Device *, PS *p) { return bind<PS, Pixel>(p, &ps); };
    v.SetVertexDeclaration = [](Device *, VD *p) {
        const auto hr = bind<VD, Declaration>(p, &vd);
        if (SUCCEEDED(hr) && !rse_block::recording)
            clearFvf();
        return hr;
    };
    v.GetVertexShader = current<VS>;
    v.GetPixelShader = current<PS>;
    v.GetVertexDeclaration = current<VD>;
    v.SetVertexShaderConstantF = writeRegisters<VertexF, float>;
    v.SetVertexShaderConstantI = writeRegisters<VertexI, int>;
    v.SetVertexShaderConstantB = writeRegisters<VertexB, BOOL>;
    v.SetPixelShaderConstantF = writeRegisters<PixelF, float>;
    v.SetPixelShaderConstantI = writeRegisters<PixelI, int>;
    v.SetPixelShaderConstantB = writeRegisters<PixelB, BOOL>;
    v.GetVertexShaderConstantF = readRegisters<VertexF, float>;
    v.GetVertexShaderConstantI = readRegisters<VertexI, int>;
    v.GetVertexShaderConstantB = readRegisters<VertexB, BOOL>;
    v.GetPixelShaderConstantF = readRegisters<PixelF, float>;
    v.GetPixelShaderConstantI = readRegisters<PixelI, int>;
    v.GetPixelShaderConstantB = readRegisters<PixelB, BOOL>;
}
