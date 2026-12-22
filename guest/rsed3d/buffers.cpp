// Буферы вершин и индексов Direct3D 9. Гостевые объекты хранят данные Lock,
// передавая только используемый диапазон в проверенный транспорт Draw*UP.
// Привязка устройства переживает Release приложения, не создавая цикла COM.
#include "block_bindings.hpp"
#include "private_data.hpp"
#include "client.hpp"
#include "streams.hpp"
#include "vertex_transfer.hpp"
using VB = IDirect3DVertexBuffer9;
using IB = IDirect3DIndexBuffer9;
using Device = IDirect3DDevice9;
static IDirect3DVertexBuffer9Vtbl vt;
static IDirect3DIndexBuffer9Vtbl it;

/// Общая раскладка VB/IB. Счётчик refs учитывает внешние ссылки, bound — привязку к потоку.
template <class T> struct Buffer {
    T object;
    ULONG refs;
    DWORD size, usage, priority, format;
    D3DPOOL pool;
    bool locked;
    unsigned bound;
    BYTE *data() { return reinterpret_cast<BYTE *>(this + 1); }
    void collect() {
        if (!refs && !bound) {
            metadata::clear(this);
            resourceBytes -= size;
            VirtualFree(this, 0, MEM_RELEASE);
        }
    }
};
struct Stream {
    Buffer<VB> *buffer;
    UINT offset, stride;
};
static Stream streams[rse_stream::limit];
static Buffer<IB> *indices;
static BYTE *scratch;
static unsigned capacity;
template <class T> static Buffer<T> *buffer(T *obj) { return reinterpret_cast<Buffer<T> *>(obj); }

template <class T> static void setBinding(Buffer<T> *&slot, Buffer<T> *next) {
    if (slot == next)
        return;
    if (slot) {
        --slot->bound;
        slot->collect();
    }
    slot = next;
    if (next)
        ++next->bound;
}
void resetStream() {
    setBinding<VB>(streams[0].buffer, nullptr);
    streams[0] = {};
}
void resetBuffers() {
    rse_stream::resetFrequencies();
    for (auto &stream : streams) {
        setBinding<VB>(stream.buffer, nullptr);
        stream = {};
    }
    if (scratch) {
        VirtualFree(scratch, 0, MEM_RELEASE);
        scratch = nullptr;
        capacity = 0;
    }
    setBinding<IB>(indices, nullptr);
}

template <class T, class V>
static HRESULT allocate(UINT size, DWORD usage, DWORD format, D3DPOOL pool, T **out, HANDLE *shared,
                        V *table) {
    if (!out)
        return D3DERR_INVALIDCALL;
    *out = nullptr;
    if (!size || shared || (pool != D3DPOOL_DEFAULT && pool != D3DPOOL_MANAGED && pool != D3DPOOL_SYSTEMMEM) ||
        usage & ~(D3DUSAGE_WRITEONLY | D3DUSAGE_DYNAMIC) ||
        (pool == D3DPOOL_MANAGED && (usage & D3DUSAGE_DYNAMIC)))
        return D3DERR_INVALIDCALL;
    if (size > (64u << 20) - resourceBytes)
        return D3DERR_OUTOFVIDEOMEMORY;
    auto *b = static_cast<Buffer<T> *>(
        VirtualAlloc(nullptr, sizeof(Buffer<T>) + size, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    if (!b)
        return E_OUTOFMEMORY;
    b->object.lpVtbl = table;
    b->size = size;
    b->usage = usage;
    b->pool = pool;
    b->format = format;
    b->refs = 1;
    resourceBytes += size;
    retainDevice();
    *out = &b->object;
    return S_OK;
}
template <class T, class Desc, D3DRESOURCETYPE type, class V> static void methods(V &table) {
    table.QueryInterface = [](T *p, REFIID id, void **out) {
        if (id == __uuidof(IDirect3DResource9))
            return query(p, __uuidof(T), out);
        return query(p, id, out);
    };
    table.AddRef = [](T *p) {
        auto *b = buffer(p);
        if (!b->refs)
            retainDevice();
        return ++b->refs;
    };
    table.Release = [](T *p) {
        auto *b = buffer(p);
        ULONG n = --b->refs;
        if (!n) {
            b->collect();
            releaseDevice();
        }
        return n;
    };
    table.GetDevice = [](T *, Device **out) {
        if (!out)
            return D3DERR_INVALIDCALL;
        *out = retainDevice();
        return S_OK;
    };
    metadata::connect<T>(table);
    table.SetPriority = [](T *p, DWORD value) {
        auto *b = buffer(p);
        DWORD old = b->priority;
        b->priority = value;
        return old;
    };
    table.GetPriority = [](T *p) { return buffer(p)->priority; };
    // Данные постоянно резидентны в памяти гостя.
    table.PreLoad = [](T *) {};
    table.GetType = [](T *) { return type; };
    table.Lock = [](T *p, UINT start, UINT size, void **out, DWORD flags) {
        auto *b = buffer(p);
        if (!out)
            return D3DERR_INVALIDCALL;
        *out = nullptr;
        if (b->locked || start >= b->size || size > b->size - start ||
            (flags & D3DLOCK_READONLY &&
             (b->usage & D3DUSAGE_WRITEONLY || flags & (D3DLOCK_NOOVERWRITE | D3DLOCK_DISCARD))) ||
            ((flags & (D3DLOCK_NOOVERWRITE | D3DLOCK_DISCARD)) && !(b->usage & D3DUSAGE_DYNAMIC)))
            return D3DERR_INVALIDCALL;
        b->locked = true;
        *out = b->data() + start;
        return S_OK;
    };
    table.Unlock = [](T *p) {
        auto *b = buffer(p);
        if (!b->locked)
            return D3DERR_INVALIDCALL;
        b->locked = false;
        return S_OK;
    };
    table.GetDesc = [](T *p, Desc *d) {
        if (!d)
            return D3DERR_INVALIDCALL;
        auto *b = buffer(p);
        d->Type = type;
        d->Usage = b->usage;
        d->Pool = b->pool;
        d->Size = b->size;
        if constexpr (type == D3DRTYPE_VERTEXBUFFER) {
            d->FVF = b->format;
            d->Format = D3DFMT_VERTEXDATA;
        } else
            d->Format = D3DFORMAT(b->format);
        return S_OK;
    };
}

static HRESULT vertices(long long first, UINT count, const BYTE *&out, UINT &stride) {
    rse_stream::Layout layout;
    if (first < 0 || first > 0xffffffffLL || !streamLayout(layout))
        return D3DERR_INVALIDCALL;
    rse_stream::Source sources[rse_stream::limit];
    for (unsigned i = 0; i < rse_stream::limit; ++i) {
        if (!layout.bytes[i])
            continue;
        const auto &s = streams[i];
        if (!s.buffer || s.buffer->locked)
            return D3DERR_INVALIDCALL;
        sources[i] = {s.buffer->data() + s.offset, s.buffer->size - s.offset, s.stride};
    }
    if (!layout.fits(sources, UINT(first), count))
        return D3DERR_INVALIDCALL;
    stride = layout.step;
    if (layout.bytes[0] == stride && sources[0].step == stride) {
        out = sources[0].data + UINT(first) * stride;
        return S_OK;
    }
    const unsigned size = count * stride;
    if (capacity < size) {
        auto *next =
            static_cast<BYTE *>(VirtualAlloc(nullptr, size, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
        if (!next)
            return E_OUTOFMEMORY;
        if (scratch)
            VirtualFree(scratch, 0, MEM_RELEASE);
        scratch = next;
        capacity = size;
    }
    layout.pack(sources, UINT(first), count, scratch);
    out = scratch;
    return S_OK;
}
static HRESULT WINAPI process(Device *, UINT first, UINT start, UINT count, VB *destination,
                              IDirect3DVertexDeclaration9 *layout, DWORD flags) {
    if (!destination || destination->lpVtbl != &vt || !count || rse_stream::instanced() ||
        (flags & ~D3DPV_DONOTCOPYDATA))
        return D3DERR_INVALIDCALL;
    auto *dst = buffer(destination);
    unsigned step = vertexBytes(dst->format);
    const auto declaration = layout ? outputDeclaration(layout,step) : 0;
    if ((layout && !declaration) || !step || dst->locked || start >= dst->size / step ||
        count > dst->size / step - start)
        return D3DERR_INVALIDCALL;
    const BYTE *src;
    UINT stride;
    const auto hr = vertices(first,count,src,stride);
    if (FAILED(hr))
        return hr;
    return transferVertices(src,stride,dst->data() + start * step,step,count,dst->format,flags,declaration);
}

void initBuffers() {
    rse_stream::initFrequencies();
    methods<VB, D3DVERTEXBUFFER_DESC, D3DRTYPE_VERTEXBUFFER>(vt);
    methods<IB, D3DINDEXBUFFER_DESC, D3DRTYPE_INDEXBUFFER>(it);
    auto &v = deviceTable;
    v.ProcessVertices = process;
    v.CreateVertexBuffer = [](Device *, UINT n, DWORD usage, DWORD fvf, D3DPOOL pool, VB **out,
                              HANDLE *shared) { return allocate(n, usage, fvf, pool, out, shared, &vt); };
    v.CreateIndexBuffer = [](Device *, UINT n, DWORD usage, D3DFORMAT fmt, D3DPOOL pool, IB **out,
                             HANDLE *shared) {
        if (fmt != D3DFMT_INDEX16 && fmt != D3DFMT_INDEX32)
            return D3DERR_INVALIDCALL;
        return allocate(n, usage, fmt, pool, out, shared, &it);
    };
    v.SetStreamSource = [](Device *, UINT slot, VB *p, UINT start, UINT step) {
        if (slot >= rse_stream::limit ||
            (p && (p->lpVtbl != &vt || start >= buffer(p)->size || step > maxVertexBytes)))
            return D3DERR_INVALIDCALL;
        if (auto *block = rse_block::recording) {
            auto &s = block->streams[slot];
            block->sources |= 1u << slot;
            block->set(s.buffer, p);
            s.offset = p ? start : 0;
            s.stride = p ? step : 0;
            return S_OK;
        }
        auto &s = streams[slot];
        setBinding(s.buffer, buffer(p));
        s.offset = p ? start : 0;
        s.stride = p ? step : 0;
        return S_OK;
    };
    v.GetStreamSource = [](Device *, UINT slot, VB **out, UINT *start, UINT *step) {
        if (slot >= rse_stream::limit || !out || !start || !step)
            return D3DERR_INVALIDCALL;
        const auto &s = streams[slot];
        *out = s.buffer ? &s.buffer->object : nullptr;
        if (*out)
            vt.AddRef(*out);
        *start = s.offset;
        *step = s.stride;
        return S_OK;
    };
    v.SetIndices = [](Device *, IB *p) {
        if (p && p->lpVtbl != &it)
            return D3DERR_INVALIDCALL;
        if (auto *block = rse_block::recording) {
            block->hasIndices = true;
            block->set(block->indices, p);
            return S_OK;
        }
        setBinding(indices, buffer(p));
        return S_OK;
    };
    v.GetIndices = [](Device *, IB **out) {
        if (!out)
            return D3DERR_INVALIDCALL;
        *out = indices ? &indices->object : nullptr;
        if (*out)
            it.AddRef(*out);
        return S_OK;
    };
    v.DrawPrimitive = [](Device *, D3DPRIMITIVETYPE type, UINT first, UINT count) {
        if (rse_stream::instanced())
            return D3DERR_INVALIDCALL;
        const BYTE *data;
        UINT stride;
        HRESULT hr = vertices(first, vertexCount(type, count), data, stride);
        return FAILED(hr) ? hr : drawVertices(type, count, data, stride);
    };
    v.DrawIndexedPrimitive = [](Device *, D3DPRIMITIVETYPE type, INT base, UINT first, UINT total, UINT start,
                                UINT count) {
        if (!indices || indices->locked)
            return D3DERR_INVALIDCALL;
        UINT unit = indices->format == D3DFMT_INDEX16 ? 2 : 4, limit = indices->size / unit;
        if (start >= limit || vertexCount(type, count) > limit - start)
            return D3DERR_INVALIDCALL;
        if (rse_stream::instanced()) {
            rse_stream::Source src[rse_stream::limit];
            for (unsigned i = 0; i < rse_stream::limit; ++i) {
                auto &s = streams[i];
                if (!s.buffer || s.buffer->locked)
                    src[i] = {nullptr, 0, 0};
                else
                    src[i] = {s.buffer->data() + s.offset, s.buffer->size - s.offset, s.stride};
            }
            return rse_stream::drawInstances(type, count, base, first, total, indices->data() + unit * start,
                                             D3DFORMAT(indices->format), src);
        }
        const BYTE *data;
        UINT stride;
        HRESULT hr = vertices((long long)base + first, total, data, stride);
        if (FAILED(hr))
            return hr;
        return drawIndices(type, first, total, count, indices->data() + unit * start,
                           D3DFORMAT(indices->format), data, stride);
    };
}
