/**
 * Кубические и объёмные текстуры Direct3D 9. Хранят тени уровней в памяти
 * гостя, при Unlock передают соответствующие грани и слои. Представления
 * IDirect3DSurface9 и IDirect3DVolume9 удерживают родительский ресурс.
 */
#include "private_data.hpp"
#include "texture_slots.hpp"
#include <type_traits>
namespace {
using Cube = IDirect3DCubeTexture9;
using Volume = IDirect3DVolumeTexture9;
using Face = IDirect3DSurface9;
using Slice = IDirect3DVolume9;
IDirect3DCubeTexture9Vtbl cubeTable;
IDirect3DVolumeTexture9Vtbl volumeTable;
IDirect3DSurface9Vtbl faces;
IDirect3DVolume9Vtbl slices;
template <class T> struct View {
    T api;
    Texture *parent;
    ULONG refs;
    unsigned level, face;
};
// Таблицы представлений граней и срезов ограничивают только объёмные и кубические текстуры.
View<Face> faceViews[256][11][6];
View<Slice> sliceViews[256][11];

template <class T> Texture *resource(T *obj) { return reinterpret_cast<Texture *>(obj); }
template <class T> View<T> *view(T *obj) { return reinterpret_cast<View<T> *>(obj); }
unsigned depth(Texture *t, unsigned level) {
    if (t->type == D3DRTYPE_CUBETEXTURE)
        return 6;
    const unsigned d = t->depth >> level;
    return d ? d : 1;
}
HRESULT upload(Texture *t, unsigned level, unsigned face) {
    if (level < t->lod) return S_OK;
    const auto &m = t->layout.level[level];
    const auto limit = (RGL_WORDS - 11) * 4 / m.bytes();
    if (!limit)
        return D3DERR_INVALIDCALL;
    unsigned stop = t->type == D3DRTYPE_CUBETEXTURE ? face + 1 : depth(t, level);
    while (face < stop) {
        const unsigned count = stop - face > limit ? limit : stop - face;
        unsigned args[]{RD_SHAPE_UPLOAD, unsigned(t - slots), level - t->lod, face, count};
        auto hr = submit(args, 5, t->data + m.offset + m.bytes() * face, m.bytes() * count);
        if (FAILED(hr))
            return hr;
        face += count;
    }
    return S_OK;
}
template <class T>
HRESULT create(unsigned w, unsigned h, unsigned d, unsigned levels, DWORD usage, D3DFORMAT fmt, D3DPOOL pool,
               T **out, HANDLE *shared) {
    if (!out)
        return D3DERR_INVALIDCALL;
    *out = nullptr;
    constexpr bool cube = std::is_same_v<T, Cube>;
    rse_texture::Layout layout;
    __stosb(reinterpret_cast<BYTE *>(&layout), 0, sizeof(layout));
    if (shared || usage || pool != D3DPOOL_MANAGED || !layout.shape(w, h, d, levels, fmt, cube))
        return D3DERR_NOTAVAILABLE;
    if (layout.bytes > (64u << 20) - resourceBytes)
        return D3DERR_OUTOFVIDEOMEMORY;
    for (unsigned i = 1; i < _countof(faceViews); ++i) {
        auto &t = slots[i];
        if (t.refs || t.bindings)
            continue;
        auto *data = static_cast<BYTE *>(
            VirtualAlloc(nullptr, layout.bytes, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
        if (!data)
            return E_OUTOFMEMORY;
        auto hr = command(RD_SHAPE_CREATE, i, cube, w, h, d, layout.count, fmt);
        if (FAILED(hr)) {
            VirtualFree(data, 0, MEM_RELEASE);
            return hr;
        }
        t.layout = layout;
        t.format = fmt;
        t.data = data;
        t.depth = d;
        t.refs = 1;
        t.priority = t.lod = 0;
        t.target = t.locked = false;
        t.uploaded = true;
        t.pool = D3DPOOL_MANAGED;
        t.pending = t.usage = 0;
        if constexpr (cube) {
            t.type = D3DRTYPE_CUBETEXTURE;
            t.cube.lpVtbl = &cubeTable;
            *out = &t.cube;
        } else {
            t.type = D3DRTYPE_VOLUMETEXTURE;
            t.volume.lpVtbl = &volumeTable;
            *out = &t.volume;
        }
        resourceBytes += layout.bytes;
        retainDevice();
        return S_OK;
    }
    return D3DERR_OUTOFVIDEOMEMORY;
}
HRESULT lock(Texture *t, unsigned level, unsigned face, D3DLOCKED_BOX *out, const D3DBOX *box, DWORD flags) {
    if (!out || level >= t->layout.count || t->locked || face >= depth(t, level) ||
        (flags & (D3DLOCK_DISCARD | D3DLOCK_NOOVERWRITE)))
        return D3DERR_INVALIDCALL;
    const auto &m = t->layout.level[level];
    unsigned offset = m.offset + face * m.bytes();
    if (box) {
        if (box->Left >= box->Right || box->Right > m.width || box->Top >= box->Bottom ||
            box->Bottom > m.height || box->Front >= box->Back || box->Back > depth(t, level) - face)
            return D3DERR_INVALIDCALL;
        offset += box->Front * m.bytes() + box->Top * m.pitch + box->Left * t->layout.element;
    }
    t->locked = true;
    t->lockedLevel = level;
    t->face = face;
    t->readOnly = (flags & D3DLOCK_READONLY) != 0;
    *out = {int(m.pitch), int(m.bytes()), t->data + offset};
    return S_OK;
}
HRESULT unlock(Texture *t, unsigned level, unsigned face) {
    if (!t->locked || t->lockedLevel != level || t->face != face)
        return D3DERR_INVALIDCALL;
    t->locked = false;
    return t->readOnly ? S_OK : upload(t, level, face);
}
template <class T, class V> void properties(V &v) {
    v.GetDevice = [](T *, IDirect3DDevice9 **out) {
        if (!out)
            return D3DERR_INVALIDCALL;
        *out = retainDevice();
        return S_OK;
    };
    metadata::connect<T>(v);
}
template <class T, class V> void base(V &v) {
    properties<T>(v);
    v.QueryInterface = [](T *obj, REFIID id, void **out) {
        if (id == __uuidof(IDirect3DResource9) || id == __uuidof(IDirect3DBaseTexture9))
            return query(obj, __uuidof(T), out);
        return query(obj, id, out);
    };
    v.AddRef = [](T *obj) { return textureTable.AddRef(&resource(obj)->object); };
    v.Release = [](T *obj) { return textureTable.Release(&resource(obj)->object); };
    v.GetType = [](T *obj) { return resource(obj)->type; };
    v.GetLevelCount = [](T *obj) { return DWORD(resource(obj)->layout.count); };
    v.GetPriority = [](T *obj) { return DWORD(resource(obj)->priority); };
    v.SetPriority = [](T *obj, DWORD value) {
        auto *t = resource(obj);
        DWORD old = t->priority;
        t->priority = value;
        return old;
    };
    v.GetLOD = [](T *obj) { return DWORD(resource(obj)->lod); };
    v.SetLOD = [](T *obj, DWORD value) { return setManagedLod(resource(obj), value); };
    v.PreLoad = [](T *obj) {
        auto *t = resource(obj);
        if (t->locked)
            return;
        for (unsigned l = 0; l < t->layout.count; ++l)
            for (unsigned face = 0; face < (std::is_same_v<T, Cube> ? 6u : 1u); ++face)
                if (FAILED(upload(t, l, face)))
                    return;
    };
    v.SetAutoGenFilterType = [](T *, D3DTEXTUREFILTERTYPE) { return D3DERR_NOTAVAILABLE; };
    v.GetAutoGenFilterType = [](T *) { return D3DTEXF_NONE; };
    // D3DUSAGE_AUTOGENMIPMAP отклонён при создании, уровни задаются приложением.
    v.GenerateMipSubLevels = [](T *obj) { obj->lpVtbl->PreLoad(obj); };
}
template <class T, class V> void child(V &v) {
    properties<T>(v);
    v.QueryInterface = [](T *obj, REFIID id, void **out) {
        if (std::is_same_v<T, Face> && id == __uuidof(IDirect3DResource9))
            return query(obj, __uuidof(T), out);
        return query(obj, id, out);
    };
    v.AddRef = [](T *obj) { return ++view(obj)->refs; };
    v.Release = [](T *obj) {
        auto *s = view(obj);
        if (!--s->refs) {
            metadata::clear(obj);
            textureTable.Release(&s->parent->object);
        }
        return s->refs;
    };
    v.GetContainer = [](T *obj, REFIID id, void **out) {
        auto *t = view(obj)->parent;
        if constexpr (std::is_same_v<T, Face>)
            return cubeTable.QueryInterface(&t->cube, id, out);
        else
            return volumeTable.QueryInterface(&t->volume, id, out);
    };
}
template <class T, class V>
HRESULT get(View<T> &s, Texture *t, unsigned level, unsigned face, T **out, V *v) {
    if (!out)
        return D3DERR_INVALIDCALL;
    if (!s.refs) {
        textureTable.AddRef(&t->object);
        s.api.lpVtbl = v;
        s.level = level;
        s.face = face;
        s.parent = t;
    }
    ++s.refs;
    *out = &s.api;
    return S_OK;
}
} // namespace
HRESULT restoreShape(Texture *t) {
    const bool cube = t->type == D3DRTYPE_CUBETEXTURE;
    const auto &base = t->layout.level[t->lod];
    auto hr = command(RD_SHAPE_CREATE, unsigned(t - slots), cube, base.width, base.height,
                      depth(t, t->lod), t->layout.count - t->lod, t->format);
    if (FAILED(hr)) return hr;
    t->uploaded = true;
    for (unsigned level = t->lod; level < t->layout.count; ++level) {
        // Для объёма upload передаёт все срезы, у куба каждая грань самостоятельна.
        for (unsigned face = 0; face < (cube ? 6u : 1u); ++face) {
            hr = upload(t, level, face);
            if (FAILED(hr)) return hr;
        }
    }
    return S_OK;
}

void initShapes() {
    base<Cube>(cubeTable);
    base<Volume>(volumeTable);
    child<Face>(faces);
    child<Slice>(slices);
    deviceTable.CreateCubeTexture = [](IDirect3DDevice9 *, UINT n, UINT levels, DWORD usage, D3DFORMAT fmt,
                                       D3DPOOL pool, Cube **out, HANDLE *shared) {
        return create(n, n, 6, levels, usage, fmt, pool, out, shared);
    };
    deviceTable.CreateVolumeTexture = [](IDirect3DDevice9 *, UINT w, UINT h, UINT d, UINT levels, DWORD usage,
                                         D3DFORMAT fmt, D3DPOOL pool, Volume **out, HANDLE *shared) {
        return create(w, h, d, levels, usage, fmt, pool, out, shared);
    };
    cubeTable.GetLevelDesc = [](Cube *obj, UINT l, D3DSURFACE_DESC *out) {
        auto *t = resource(obj);
        if (!out || l >= t->layout.count)
            return D3DERR_INVALIDCALL;
        auto &m = t->layout.level[l];
        *out = {t->format, D3DRTYPE_SURFACE, 0, D3DPOOL_MANAGED, D3DMULTISAMPLE_NONE, 0, m.width, m.height};
        return S_OK;
    };
    volumeTable.GetLevelDesc = [](Volume *obj, UINT l, D3DVOLUME_DESC *out) {
        auto *t = resource(obj);
        if (!out || l >= t->layout.count)
            return D3DERR_INVALIDCALL;
        auto &m = t->layout.level[l];
        *out = {t->format, D3DRTYPE_VOLUME, 0, D3DPOOL_MANAGED, m.width, m.height, depth(t, l)};
        return S_OK;
    };
    cubeTable.LockRect = [](Cube *obj, D3DCUBEMAP_FACES f, UINT l, D3DLOCKED_RECT *out, const RECT *r,
                            DWORD flags) {
        if (!out || unsigned(f) >= 6)
            return D3DERR_INVALIDCALL;
        D3DBOX region{};
        if (r)
            region = {UINT(r->left), UINT(r->top), UINT(r->right), UINT(r->bottom), 0, 1};
        D3DLOCKED_BOX b;
        auto hr = lock(resource(obj), l, f, &b, r ? &region : nullptr, flags);
        if (SUCCEEDED(hr))
            *out = {b.RowPitch, b.pBits};
        return hr;
    };
    cubeTable.UnlockRect = [](Cube *obj, D3DCUBEMAP_FACES f, UINT l) { return unlock(resource(obj), l, f); };
    cubeTable.AddDirtyRect = [](Cube *obj, D3DCUBEMAP_FACES f, const RECT *) {
        return unsigned(f) < 6 && !resource(obj)->locked ? upload(resource(obj), 0, f) : D3DERR_INVALIDCALL;
    };
    volumeTable.LockBox = [](Volume *obj, UINT l, D3DLOCKED_BOX *out, const D3DBOX *box, DWORD flags) {
        return lock(resource(obj), l, 0, out, box, flags);
    };
    volumeTable.UnlockBox = [](Volume *obj, UINT l) { return unlock(resource(obj), l, 0); };
    volumeTable.AddDirtyBox = [](Volume *obj, const D3DBOX *) {
        return resource(obj)->locked ? D3DERR_INVALIDCALL : upload(resource(obj), 0, 0);
    };
    cubeTable.GetCubeMapSurface = [](Cube *obj, D3DCUBEMAP_FACES f, UINT l, Face **out) {
        auto *t = resource(obj);
        if (unsigned(f) >= 6 || l >= t->layout.count)
            return D3DERR_INVALIDCALL;
        return get(faceViews[t - slots][l][f], t, l, f, out, &faces);
    };
    volumeTable.GetVolumeLevel = [](Volume *obj, UINT l, Slice **out) {
        auto *t = resource(obj);
        if (l >= t->layout.count)
            return D3DERR_INVALIDCALL;
        return get(sliceViews[t - slots][l], t, l, 0, out, &slices);
    };
    faces.GetDesc = [](Face *p, D3DSURFACE_DESC *out) {
        auto *v = view(p);
        return cubeTable.GetLevelDesc(&v->parent->cube, v->level, out);
    };
    faces.LockRect = [](Face *p, D3DLOCKED_RECT *out, const RECT *r, DWORD flags) {
        auto *v = view(p);
        return cubeTable.LockRect(&v->parent->cube, D3DCUBEMAP_FACES(v->face), v->level, out, r, flags);
    };
    faces.UnlockRect = [](Face *p) {
        auto *v = view(p);
        return unlock(v->parent, v->level, v->face);
    };
    faces.GetType = [](Face *) { return D3DRTYPE_SURFACE; };
    faces.SetPriority = [](Face *p, DWORD x) { return cubeTable.SetPriority(&view(p)->parent->cube, x); };
    faces.GetPriority = [](Face *p) { return cubeTable.GetPriority(&view(p)->parent->cube); };
    faces.PreLoad = [](Face *p) {
        auto *v = view(p);
        upload(v->parent, v->level, v->face);
    };
    faces.GetDC = [](Face *, HDC *) { return D3DERR_NOTAVAILABLE; };
    faces.ReleaseDC = [](Face *, HDC) { return D3DERR_INVALIDCALL; };
    slices.GetDesc = [](Slice *p, D3DVOLUME_DESC *out) {
        auto *v = view(p);
        return volumeTable.GetLevelDesc(&v->parent->volume, v->level, out);
    };
    slices.LockBox = [](Slice *p, D3DLOCKED_BOX *out, const D3DBOX *b, DWORD flags) {
        auto *v = view(p);
        return lock(v->parent, v->level, 0, out, b, flags);
    };
    slices.UnlockBox = [](Slice *p) {
        auto *v = view(p);
        return unlock(v->parent, v->level, 0);
    };
}
