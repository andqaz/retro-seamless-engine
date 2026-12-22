/**
 * Геометрия Direct3D 2–7. Приводит непосредственный режим, массивы и
 * IDirect3DVertexBuffer к единой проверке FVF и диапазонов индексов.
 */
#include "legacy7.hpp"
#include "vertex_transfer.hpp"
#include "strided7.hpp"
namespace rse7 {
HRESULT transformVertices(Device *device, DWORD srcFormat, const BYTE *src, DWORD dstFormat,
                          BYTE *dst, DWORD count, bool lighting, DWORD flags) {
    if (device != active || !device || (srcFormat & 14) != D3DFVF_XYZ ||
        (dstFormat & 14) != D3DFVF_XYZRHW || (lighting && !(srcFormat & D3DFVF_NORMAL)))
        return DDERR_INVALIDPARAMS;
    DWORD previous = 0;
    auto hr = read(RD_RENDER, D3DRENDERSTATE_LIGHTING, &previous);
    if (FAILED(hr)) return hr;
    if (device->fvf != srcFormat) {
        hr = send(RD_FVF,srcFormat);
        if (FAILED(hr)) return hr;
        device->fvf = srcFormat;
    }
    const bool change = (previous != 0) != lighting;
    if (change && FAILED(hr = send(RD_RENDER,D3DRENDERSTATE_LIGHTING,lighting)))
        return hr;
    hr = transferVertices(src,vertexBytes(srcFormat),dst,vertexBytes(dstFormat),count,dstFormat,flags);
    if (change) {
        const auto restore = send(RD_RENDER,D3DRENDERSTATE_LIGHTING,previous);
        if (FAILED(restore)) return restore;
    }
    return hr;
}
namespace {
unsigned primitives(D3DPRIMITIVETYPE type, unsigned n) {
    switch (type) {
    case D3DPT_POINTLIST:
        return n;
    case D3DPT_LINELIST:
        return n / 2;
    case D3DPT_LINESTRIP:
        return n > 1 ? n - 1 : 0;
    case D3DPT_TRIANGLELIST:
        return n / 3;
    case D3DPT_TRIANGLESTRIP:
    case D3DPT_TRIANGLEFAN:
        return n > 2 ? n - 2 : 0;
    default:
        return 0;
    }
}
struct Buffer {
    ULONG refs;
    Face<IDirect3DVertexBuffer> old;
    Face<IDirect3DVertexBuffer7> modern;
    D3DVERTEXBUFFERDESC desc;
    BYTE *data;
    DWORD bytes;
    bool locked;
    HRESULT query(REFIID id, void **out) {
        if (id == unknown || id == IID_IDirect3DVertexBuffer)
            return expose(old, this, out);
        if (id == IID_IDirect3DVertexBuffer7)
            return expose(modern, this, out);
        return E_NOINTERFACE;
    }
    void close() { VirtualFree(data, 0, MEM_RELEASE); }
};
HRESULT create(D3DVERTEXBUFFERDESC *desc, REFIID id, void **out) {
    if (!out || !desc || desc->dwSize != sizeof(*desc) || !desc->dwNumVertices || desc->dwNumVertices > 65535)
        return DDERR_INVALIDPARAMS;
    *out = nullptr;
    auto stride = vertexBytes(desc->dwFVF);
    if (!stride)
        return DDERR_INVALIDPARAMS;
    auto *b = allocate<Buffer>();
    if (!b)
        return E_OUTOFMEMORY;
    b->bytes = desc->dwNumVertices * stride;
    b->data = static_cast<BYTE *>(VirtualAlloc(nullptr, b->bytes, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    if (!b->data) {
        HeapFree(GetProcessHeap(), 0, b);
        return E_OUTOFMEMORY;
    }
    b->desc = *desc;
    return b->query(id, out);
}
template <class T> void vertexBuffer() {
    auto &v = init<T, Buffer>();
    v.Lock = [](T *p, DWORD, void **out, DWORD *n) {
        auto *b = owner<Buffer>(p);
        if (!out || b->locked)
            return DDERR_INVALIDPARAMS;
        b->locked = true;
        *out = b->data;
        if (n)
            *n = b->bytes;
        return DD_OK;
    };
    v.Unlock = [](T *p) {
        auto *b = owner<Buffer>(p);
        if (!b->locked)
            return DDERR_NOTLOCKED;
        b->locked = false;
        return DD_OK;
    };
    v.GetVertexBufferDesc = [](T *p, D3DVERTEXBUFFERDESC *out) {
        if (!out || out->dwSize != sizeof(*out))
            return DDERR_INVALIDPARAMS;
        *out = owner<Buffer>(p)->desc;
        return DD_OK;
    };
}
template <class T, class B>
HRESULT draw(T *p, D3DPRIMITIVETYPE kind, B *vb, DWORD first, DWORD n, WORD *idx, DWORD count) {
    if (!vb || vb->lpVtbl != &table<B>)
        return DDERR_INVALIDPARAMS;
    auto *b = owner<Buffer>(vb);
    if (b->locked || first >= b->desc.dwNumVertices || n > b->desc.dwNumVertices - first)
        return DDERR_INVALIDPARAMS;
    return render(owner<Device>(p), kind, b->desc.dwFVF, b->data + first * vertexBytes(b->desc.dwFVF), n, idx,
                  count);
}
HRESULT processRange(Buffer *dst, DWORD ops, DWORD start, DWORD count, DWORD flags) {
    if (!(ops & D3DVOP_TRANSFORM) || (ops & ~(D3DVOP_TRANSFORM | D3DVOP_LIGHT)) ||
        (flags & ~D3DPV_DONOTCOPYDATA))
        return DDERR_UNSUPPORTED;
    if (dst->locked || !count || start >= dst->desc.dwNumVertices || count > dst->desc.dwNumVertices - start)
        return DDERR_INVALIDPARAMS;
    return DD_OK;
}

template <class T, class B> void connect() {
    table<T>.DrawPrimitiveStrided = [](T *p, D3DPRIMITIVETYPE k, DWORD f, D3DDRAWPRIMITIVESTRIDEDDATA *src,
                                      DWORD count, DWORD) {
        return withStridedVertices(src, f, count, [&](const BYTE *data) {
            return render(owner<Device>(p), k, f, data, count, nullptr, 0);
        });
    };
    table<T>.DrawIndexedPrimitiveStrided = [](T *p, D3DPRIMITIVETYPE k, DWORD f, D3DDRAWPRIMITIVESTRIDEDDATA *src,
                                             DWORD n, WORD *idx, DWORD count, DWORD) -> HRESULT {
        if (!idx || !count)
            return DDERR_INVALIDPARAMS;
        return withStridedVertices(src, f, n, [&](const BYTE *data) {
            return render(owner<Device>(p), k, f, data, n, idx, count);
        });
    };
    vertexBuffer<B>();
    table<B>.ProcessVertices = [](B *output, DWORD ops, DWORD start, DWORD count, B *source,
                                   DWORD first, T *device, DWORD flags) -> HRESULT {
        if (!source || source->lpVtbl != &table<B> || !device || device->lpVtbl != &table<T> || !count)
            return DDERR_INVALIDPARAMS;
        auto *src = owner<Buffer>(source), *dst = owner<Buffer>(output);
        const auto hr = processRange(dst, ops, start, count, flags);
        if (FAILED(hr)) return hr;
        if (src->locked || first >= src->desc.dwNumVertices ||
            count > src->desc.dwNumVertices - first)
            return DDERR_INVALIDPARAMS;
        return transformVertices(owner<Device>(device), src->desc.dwFVF,
            src->data + first * vertexBytes(src->desc.dwFVF), dst->desc.dwFVF,
            dst->data + start * vertexBytes(dst->desc.dwFVF), count, (ops & D3DVOP_LIGHT)!=0, flags);
    };
    table<T>.DrawPrimitiveVB = [](T *p, D3DPRIMITIVETYPE kind, B *vb, DWORD first, DWORD n, DWORD) {
        return draw(p, kind, vb, first, n, nullptr, 0);
    };
}
constexpr unsigned batchBytes = 1u << 20;
HRESULT start(Device *d, D3DPRIMITIVETYPE type, DWORD f, const void *data, DWORD count) {
    if (!d->scene || d->batchFormat || !vertexBytes(f) || count > 65535)
        return DDERR_INVALIDPARAMS;
    if (!d->batch)
        d->batch =
            static_cast<BYTE *>(VirtualAlloc(nullptr, batchBytes, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
    if (!d->batch)
        return E_OUTOFMEMORY;
    d->primitive = type;
    d->batchFormat = f;
    d->batchCount = count;
    d->indexCount = 0;
    d->indexed = data;
    return DD_OK;
}
template <class T, class F> void batch() {
    auto &v = table<T>;
    v.Begin = [](T *p, D3DPRIMITIVETYPE type, F f, DWORD) {
        return start(owner<Device>(p), type, format(f), nullptr, 0);
    };
    v.BeginIndexed = [](T *p, D3DPRIMITIVETYPE type, F f, void *data, DWORD n, DWORD) {
        return data && n ? start(owner<Device>(p), type, format(f), data, n) : DDERR_INVALIDPARAMS;
    };
    v.Vertex = [](T *p, void *data) {
        auto *d = owner<Device>(p);
        auto size = vertexBytes(d->batchFormat);
        if (!data || !size || d->indexed || d->batchCount >= batchBytes / size)
            return DDERR_INVALIDPARAMS;
        __movsb(d->batch + d->batchCount * size, static_cast<BYTE *>(data), size);
        ++d->batchCount;
        return DD_OK;
    };
    v.Index = [](T *p, WORD i) {
        auto *d = owner<Device>(p);
        if (!d->batchFormat || !d->indexed || i >= d->batchCount || d->indexCount >= batchBytes / 2)
            return DDERR_INVALIDPARAMS;
        reinterpret_cast<WORD *>(d->batch)[d->indexCount++] = i;
        return DD_OK;
    };
    v.End = [](T *p, DWORD) {
        auto *d = owner<Device>(p);
        DWORD f = d->batchFormat;
        d->batchFormat = 0;
        return render(d, d->primitive, f, d->indexed ? d->indexed : d->batch, d->batchCount,
                      d->indexed ? reinterpret_cast<WORD *>(d->batch) : nullptr, d->indexCount);
    };
}
} // namespace
HRESULT render(Device *d, D3DPRIMITIVETYPE kind, DWORD f, const void *vertices, DWORD n, const WORD *indices,
               DWORD count) {
    const auto step = vertexBytes(f);
    const unsigned size = indices ? count : n;
    const unsigned total = primitives(kind, size);
    if (!d->scene || !vertices || !step || !n || n > 65536 || !total || vertexCount(kind, total) != size ||
        count > RGL_WORDS - 10 || n * step / 4 > RGL_WORDS - 10 - count)
        return DDERR_INVALIDPARAMS;
    if (d->fvf != f) {
        auto hr = send(RD_FVF, f);
        if (FAILED(hr))
            return hr;
        d->fvf = f;
    }
    if (!indices) {
        const unsigned args[]{RD_DRAW, unsigned(kind), total};
        return submit(args, 3, vertices, n * step);
    }
    for (unsigned i = 0; i < count; ++i)
        if (indices[i] >= n)
            return DDERR_INVALIDPARAMS;
    const unsigned args[]{RD_INDEXED, unsigned(kind), total, n};
    auto *buf = static_cast<unsigned *>(HeapAlloc(GetProcessHeap(), 0, count * 4 + n * step));
    if (!buf)
        return E_OUTOFMEMORY;
    for (unsigned i = 0; i < count; ++i)
        buf[i] = indices[i];
    __movsb(reinterpret_cast<BYTE *>(buf + count), static_cast<const BYTE *>(vertices), n * step);
    auto hr = submit(args, 4, buf, count * 4 + n * step);
    HeapFree(GetProcessHeap(), 0, buf);
    return hr;
}
void initGeometry() {
    batch<IDirect3DDevice2, D3DVERTEXTYPE>();
    batch<IDirect3DDevice3, DWORD>();
    connect<IDirect3DDevice3, IDirect3DVertexBuffer>();
    connect<IDirect3DDevice7, IDirect3DVertexBuffer7>();
    table<IDirect3D3>.CreateVertexBuffer = [](IDirect3D3 *, D3DVERTEXBUFFERDESC *desc,
                                              IDirect3DVertexBuffer **out, DWORD, IUnknown *outer) {
        return outer ? CLASS_E_NOAGGREGATION
                     : create(desc, IID_IDirect3DVertexBuffer, reinterpret_cast<void **>(out));
    };
    table<IDirect3DVertexBuffer7>.ProcessVerticesStrided = [](IDirect3DVertexBuffer7 *out, DWORD ops,
        DWORD start, DWORD count, D3DDRAWPRIMITIVESTRIDEDDATA *src, DWORD format,
        IDirect3DDevice7 *device, DWORD flags) -> HRESULT {
        if (!device || device->lpVtbl != &table<IDirect3DDevice7>)
            return DDERR_INVALIDPARAMS;
        auto *dst = owner<Buffer>(out);
        const auto hr = processRange(dst, ops, start, count, flags);
        if (FAILED(hr)) return hr;
        return withStridedVertices(src, format, count, [&](const BYTE *data) {
            return transformVertices(owner<Device>(device), format, data, dst->desc.dwFVF,
                dst->data + start * vertexBytes(dst->desc.dwFVF), count, (ops & D3DVOP_LIGHT) != 0, flags);
        });
    };
    table<IDirect3D7>.CreateVertexBuffer = [](IDirect3D7 *, D3DVERTEXBUFFERDESC *desc,
                                              IDirect3DVertexBuffer7 **out, DWORD) {
        return create(desc, IID_IDirect3DVertexBuffer7, reinterpret_cast<void **>(out));
    };
    table<IDirect3DDevice7>.DrawIndexedPrimitiveVB = [](IDirect3DDevice7 *p, D3DPRIMITIVETYPE k,
                                                        IDirect3DVertexBuffer7 *vb, DWORD first, DWORD n,
                                                        WORD *idx, DWORD count, DWORD) {
        return idx ? draw(p, k, vb, first, n, idx, count) : DDERR_INVALIDPARAMS;
    };
    table<IDirect3DDevice3>.DrawIndexedPrimitiveVB = [](IDirect3DDevice3 *p, D3DPRIMITIVETYPE k,
                                                        IDirect3DVertexBuffer *vb, WORD *idx, DWORD count,
                                                        DWORD) {
        if (!vb || !idx || vb->lpVtbl != &table<IDirect3DVertexBuffer>)
            return DDERR_INVALIDPARAMS;
        return draw(p, k, vb, 0, owner<Buffer>(vb)->desc.dwNumVertices, idx, count);
    };
}
} // namespace rse7
