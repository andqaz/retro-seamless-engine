/**
 * Исполнитель команд первого Direct3D. Проверяет границы, типы записей,
 * номера матриц и индексы примитивов отдельным проходом до изменения HAL.
 * Данные вершин остаются в частном буфере вызывающего устройства.
 */
#include "execute_vertices.hpp"
namespace rse7 {
namespace {
using E = IDirect3DExecuteBuffer;
using D = IDirect3DDevice;
struct Buffer {
    ULONG refs;
    Face<E> api;
    Device *device;
    D3DEXECUTEDATA info;
    ExecuteVertices geometry;
    BYTE *bytes;
    DWORD size;
    bool locked;
    HRESULT query(REFIID id, void **out) {
        if (id == unknown || id == IID_IDirect3DExecuteBuffer)
            return expose(api, this, out);
        return E_NOINTERFACE;
    }
    void close() {
        geometry.close();
        VirtualFree(bytes, 0, MEM_RELEASE);
        drop(device);
    }
};
D3DMATRIX *matrix(Device *d, DWORD h) { return h < _countof(d->matrices) ? d->matrices[h] : nullptr; }
void multiply(D3DMATRIX &dst, const D3DMATRIX &a, const D3DMATRIX &b) {
    float result[4][4], left[4][4], right[4][4];
    __stosb(reinterpret_cast<BYTE *>(result), 0, sizeof(result));
    static_assert(sizeof(result) == sizeof(a));
    __movsb(reinterpret_cast<BYTE *>(left), reinterpret_cast<const BYTE *>(&a), sizeof(a));
    __movsb(reinterpret_cast<BYTE *>(right), reinterpret_cast<const BYTE *>(&b), sizeof(b));
    for (unsigned y = 0; y < 4; ++y)
        for (unsigned x = 0; x < 4; ++x)
            for (unsigned k = 0; k < 4; ++k)
                result[y][x] += left[y][k] * right[k][x];
    __movsb(reinterpret_cast<BYTE *>(&dst), reinterpret_cast<const BYTE *>(result), sizeof(dst));
}
unsigned recordSize(BYTE op) {
    switch (op) {
    case D3DOP_POINT:
        return sizeof(D3DPOINT);
    case D3DOP_LINE:
        return sizeof(D3DLINE);
    case D3DOP_TRIANGLE:
        return sizeof(D3DTRIANGLE);
    case D3DOP_STATERENDER:
    case D3DOP_TEXTURELOAD:
        return sizeof(D3DTEXTURELOAD);
    case D3DOP_BRANCHFORWARD:
        return sizeof(D3DBRANCH);
    case D3DOP_STATELIGHT:
    case D3DOP_STATETRANSFORM:
        return sizeof(D3DSTATE);
    case D3DOP_MATRIXLOAD:
        return sizeof(D3DMATRIXLOAD);
    case D3DOP_MATRIXMULTIPLY:
        return sizeof(D3DMATRIXMULTIPLY);
    case D3DOP_PROCESSVERTICES:
        return sizeof(D3DPROCESSVERTICES);
    case D3DOP_SETSTATUS:
        return sizeof(D3DSTATUS);
    default:
        return 0;
    }
}
HRESULT walk(Buffer *b, bool run, DWORD *failure) {
    const auto &info = b->info;
    if (b->locked || !info.dwInstructionLength)
        return DDERR_INVALIDPARAMS;
    auto *d = b->device;
    auto &vertices = b->geometry;
    vertices.reset(b->bytes + info.dwVertexOffset, info.dwVertexCount);
    auto status = info.dsStatus;
    unsigned pos = info.dwInstructionOffset, stop = pos + info.dwInstructionLength;
    while (stop - pos >= sizeof(D3DINSTRUCTION)) {
        if (failure)
            *failure = pos;
        const unsigned commandStart = pos;
        auto ins = *reinterpret_cast<const D3DINSTRUCTION *>(b->bytes + pos);
        pos += sizeof(ins);
        if (ins.bOpcode == D3DOP_EXIT)
            return ins.wCount ? DDERR_INVALIDPARAMS : DD_OK;
        const unsigned size = recordSize(ins.bOpcode);
        if (!size)
            return DDERR_UNSUPPORTED;
        if (ins.bSize != size || ins.wCount > (stop - pos) / size)
            return DDERR_INVALIDPARAMS;
        if (ins.bOpcode == D3DOP_LINE || ins.bOpcode == D3DOP_TRIANGLE) {
            auto hr = vertices.indexed(d, ins, b->bytes + pos, run);
            if (FAILED(hr))
                return hr;
            pos += size * ins.wCount;
            continue;
        }
        if (ins.bOpcode == D3DOP_BRANCHFORWARD) {
            // Смещение отсчитывается от заголовка инструкции. Запрещаем
            // переходы внутрь текущей команды и переполнение при сложении.
            const unsigned end = pos + ins.wCount * size;
            unsigned next = end;
            for (unsigned i = 0; i < ins.wCount; ++i) {
                auto &a = *reinterpret_cast<const D3DBRANCH *>(b->bytes + pos + i * size);
                if (a.dwOffset && (a.dwOffset < end - commandStart ||
                                   a.dwOffset > stop - commandStart - sizeof(D3DINSTRUCTION)))
                    return DDERR_INVALIDPARAMS;
                if (((status.dwStatus & a.dwMask) == a.dwValue) != (a.bNegate != FALSE)) {
                    if (!a.dwOffset)
                        return DD_OK;
                    next = commandStart + a.dwOffset;
                    break;
                }
            }
            pos = next;
            continue;
        }
        for (unsigned i = 0; i < ins.wCount; ++i, pos += size) {
            auto *p = b->bytes + pos;
            HRESULT hr = DD_OK;
            switch (ins.bOpcode) {
            case D3DOP_STATELIGHT: {
                auto &a = *reinterpret_cast<D3DSTATE *>(p);
                hr = lightState(d, a.dlstLightStateType, a.dwArg[0], run);
                break;
            }
            case D3DOP_TEXTURELOAD: {
                const auto &a = *reinterpret_cast<D3DTEXTURELOAD *>(p);
                if (a.hDestTexture >= _countof(surfaces) || a.hSrcTexture >= _countof(surfaces))
                    return DDERR_INVALIDPARAMS;
                auto *src = surfaces[a.hSrcTexture], *dst = surfaces[a.hDestTexture];
                if (!src || !dst || src == dst || !(src->caps & DDSCAPS_TEXTURE) ||
                    !(dst->caps & DDSCAPS_TEXTURE) || src->draw != d->target->draw ||
                    dst->draw != src->draw || src->width != dst->width || src->height != dst->height ||
                    src->format.dwRGBBitCount != dst->format.dwRGBBitCount)
                    return DDERR_INVALIDPARAMS;
                if (run) {
                    hr = copy(dst, nullptr, src, nullptr, 0, nullptr);
                    for (unsigned j = 0; j < _countof(d->textures) && SUCCEEDED(hr); ++j)
                        if (d->textures[j] == dst)
                            hr = bind(d, j, dst);
                }
                break;
            }
            case D3DOP_STATERENDER: {
                auto &a = *reinterpret_cast<D3DSTATE *>(p);
                if (run)
                    hr = renderState(d, a.drstRenderStateType, a.dwArg[0]);
                break;
            }
            case D3DOP_STATETRANSFORM: {
                auto &a = *reinterpret_cast<D3DSTATE *>(p);
                auto *m = matrix(d, a.dwArg[0]);
                if (!m)
                    return DDERR_INVALIDPARAMS;
                if (run)
                    hr = write(RD_TRANSFORM, matrixKey(a.dtstTransformStateType), m);
                break;
            }
            case D3DOP_MATRIXLOAD: {
                auto &a = *reinterpret_cast<D3DMATRIXLOAD *>(p);
                auto *dst = matrix(d, a.hDestMatrix), *src = matrix(d, a.hSrcMatrix);
                if (!dst || !src)
                    return DDERR_INVALIDPARAMS;
                if (run)
                    *dst = *src;
                break;
            }
            case D3DOP_MATRIXMULTIPLY: {
                auto &a = *reinterpret_cast<D3DMATRIXMULTIPLY *>(p);
                auto *dst = matrix(d, a.hDestMatrix), *left = matrix(d, a.hSrcMatrix1),
                     *right = matrix(d, a.hSrcMatrix2);
                if (!dst || !left || !right)
                    return DDERR_INVALIDPARAMS;
                if (run)
                    multiply(*dst, *left, *right);
                break;
            }
            case D3DOP_PROCESSVERTICES: {
                const auto &a = *reinterpret_cast<const D3DPROCESSVERTICES *>(p);
                hr = vertices.process(d, a, status, run);
                if (run && SUCCEEDED(hr) && (a.dwFlags & D3DPROCESSVERTICES_UPDATEEXTENTS))
                    b->info.dsStatus = status;
                break;
            }
            case D3DOP_POINT: {
                const auto &a = *reinterpret_cast<const D3DPOINT *>(p);
                if (!a.wCount)
                    return DDERR_INVALIDPARAMS;
                for (unsigned j = 0; j < a.wCount; ++j)
                    if (!vertices.contains(a.wFirst + j))
                        return DDERR_INVALIDPARAMS;
                if (run)
                    hr = render(d, D3DPT_POINTLIST, vertices.format, vertices.data(a.wFirst), a.wCount,
                                nullptr, 0);
                break;
            }
            case D3DOP_SETSTATUS: {
                const auto &value = *reinterpret_cast<D3DSTATUS *>(p);
                if (value.dwFlags & ~D3DSETSTATUS_ALL)
                    return DDERR_INVALIDPARAMS;
                if (value.dwFlags & D3DSETSTATUS_STATUS)
                    status.dwStatus = value.dwStatus;
                if (value.dwFlags & D3DSETSTATUS_EXTENTS)
                    status.drExtent = value.drExtent;
                status.dwFlags |= value.dwFlags;
                if (run)
                    b->info.dsStatus = status;
                break;
            }
            }
            if (FAILED(hr))
                return hr;
        }
    }
    return DDERR_INVALIDPARAMS;
}
void buffers() {
    auto &v = init<E, Buffer>();
    v.Lock = [](E *p, D3DEXECUTEBUFFERDESC *out) {
        auto *b = owner<Buffer>(p);
        if (!out || out->dwSize != sizeof(*out) || b->locked)
            return DDERR_INVALIDPARAMS;
        *out = {sizeof(*out), D3DDEB_BUFSIZE | D3DDEB_LPDATA | D3DDEB_CAPS, D3DDEBCAPS_SYSTEMMEMORY, b->size,
                b->bytes};
        b->locked = true;
        return DD_OK;
    };
    v.Unlock = [](E *p) {
        auto *b = owner<Buffer>(p);
        if (!b->locked)
            return DDERR_NOTLOCKED;
        b->locked = false;
        return DD_OK;
    };
    v.SetExecuteData = [](E *p, D3DEXECUTEDATA *a) {
        auto *b = owner<Buffer>(p);
        if (!a || b->locked || a->dwSize != sizeof(*a) || a->dwVertexCount > 65535 ||
            a->dwVertexOffset > b->size ||
            a->dwVertexCount > (b->size - a->dwVertexOffset) / sizeof(D3DTLVERTEX) ||
            a->dwInstructionOffset > b->size || a->dwInstructionLength > b->size - a->dwInstructionOffset)
            return DDERR_INVALIDPARAMS;
        b->info = *a;
        return DD_OK;
    };
    v.GetExecuteData = [](E *p, D3DEXECUTEDATA *out) {
        if (!out || out->dwSize != sizeof(*out))
            return DDERR_INVALIDPARAMS;
        *out = owner<Buffer>(p)->info;
        return DD_OK;
    };
    v.Validate = [](E *p, DWORD *offset, LPD3DVALIDATECALLBACK cb, void *data, DWORD) {
        DWORD pos = 0;
        auto hr = walk(owner<Buffer>(p), false, &pos);
        if (FAILED(hr)) {
            if (offset)
                *offset = pos;
            if (cb)
                cb(data, pos);
        }
        return hr;
    };
}
} // namespace
void initExecute() {
    buffers();
    auto &v = table<D>;
    v.CreateExecuteBuffer = [](D *p, D3DEXECUTEBUFFERDESC *desc, E **out, IUnknown *outer) {
        if (!desc || !out || outer || desc->dwSize != sizeof(*desc) || !desc->dwBufferSize ||
            desc->dwBufferSize > (4u << 20) || !(desc->dwFlags & D3DDEB_BUFSIZE) ||
            ((desc->dwFlags & D3DDEB_LPDATA) && !desc->lpData))
            return DDERR_INVALIDPARAMS;
        *out = nullptr;
        auto *b = allocate<Buffer>();
        if (!b)
            return E_OUTOFMEMORY;
        b->size = desc->dwBufferSize;
        b->bytes =
            static_cast<BYTE *>(VirtualAlloc(nullptr, b->size, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
        if (!b->bytes) {
            HeapFree(GetProcessHeap(), 0, b);
            return E_OUTOFMEMORY;
        }
        if (desc->dwFlags & D3DDEB_LPDATA)
            __movsb(b->bytes, static_cast<BYTE *>(desc->lpData), b->size);
        b->device = owner<Device>(p);
        ++b->device->refs;
        b->info.dwSize = sizeof(b->info);
        return b->query(IID_IDirect3DExecuteBuffer, reinterpret_cast<void **>(out));
    };
    v.Execute = [](D *p, E *obj, IDirect3DViewport *vp, DWORD) {
        auto *d = owner<Device>(p);
        if (!d->scene || !obj || obj->lpVtbl != &table<E> || !vp ||
            vp->lpVtbl != &table<IDirect3DViewport> || owner<View>(vp)->device != d)
            return DDERR_INVALIDPARAMS;
        auto *b = owner<Buffer>(obj);
        if (b->device != d)
            return DDERR_INVALIDPARAMS;
        auto hr = walk(b, false, nullptr);
        if (SUCCEEDED(hr))
            hr = selectView(d, owner<View>(vp));
        return FAILED(hr) ? hr : walk(b, true, nullptr);
    };
    v.CreateMatrix = [](D *p, DWORD *out) {
        if (!out)
            return DDERR_INVALIDPARAMS;
        auto *d = owner<Device>(p);
        for (DWORD i = 1; i < _countof(d->matrices); ++i)
            if (!d->matrices[i]) {
                auto *m = allocate<D3DMATRIX>();
                if (!m)
                    return E_OUTOFMEMORY;
                m->_11 = m->_22 = m->_33 = m->_44 = 1;
                d->matrices[i] = m;
                *out = i;
                return DD_OK;
            }
        return E_OUTOFMEMORY;
    };
    v.GetMatrix = [](D *p, DWORD id, D3DMATRIX *out) {
        auto *m = matrix(owner<Device>(p), id);
        if (!m || !out)
            return DDERR_INVALIDPARAMS;
        *out = *m;
        return DD_OK;
    };
    v.SetMatrix = [](D *p, DWORD id, D3DMATRIX *value) {
        auto *m = matrix(owner<Device>(p), id);
        if (!m || !value)
            return DDERR_INVALIDPARAMS;
        *m = *value;
        return DD_OK;
    };
    v.DeleteMatrix = [](D *p, DWORD id) {
        auto *d = owner<Device>(p);
        auto *m = matrix(d, id);
        if (!m)
            return DDERR_INVALIDPARAMS;
        HeapFree(GetProcessHeap(), 0, m);
        d->matrices[id] = nullptr;
        return DD_OK;
    };
}
} // namespace rse7
