// Управляемые текстуры и mip-уровни Direct3D 9. Данные LockRect остаются в госте,
// при UnlockRect передаются через проверяемый пакет без адресов приложения.
#include "block_bindings.hpp"
#include "private_data.hpp"
#include "texture_slots.hpp"
#include "mip_transfer.hpp"
Texture slots[textureSlots];
// Старые CPU-фильтры карт рельефа читают соседний тексель даже на краю.
// Нулевые поля остаются в госте, шаг и объём передаваемых уровней не меняются.
static unsigned borderBytes(const rse_texture::Layout &layout) {
    return layout.block == 1 ? (layout.level[0].pitch + 31u) & ~15u : 0u;
}
static Texture *stages[samplerCount];
unsigned resourceBytes;
// Для индексов учитываем реальный размер текстуры на ускорителе.
static unsigned residentBytes(const rse_texture::Layout &layout, D3DFORMAT format) {
    if (!rse_texture::indexed(format))
        return layout.bytes;
    unsigned bytes = 0;
    for (unsigned i = 0; i < layout.count; ++i)
        bytes += layout.level[i].width * layout.level[i].height * 4;
    return bytes;
}
static HRESULT upload(Texture *t, unsigned level) {
    // Подробные уровни остаются в памяти гостя до следующего снижения LOD.
    if (level < t->lod) {
        t->pending &= ~(1u << level);
        return S_OK;
    }
    if (rse_texture::indexed(t->format)) {
        const auto hr = uploadIndexed(*t, level);
        if (SUCCEEDED(hr))
            t->pending &= ~(1u << level);
        return hr;
    }
    if (!t->uploaded && (t->usage & D3DUSAGE_AUTOGENMIPMAP)) {
        const auto hr = ensureAutoMip(t);
        if (FAILED(hr)) return hr;
    }
    const auto &base = t->layout.level[t->lod];
    const auto &mip = t->layout.level[level];
    const auto hr = transferMip(unsigned(t-slots), base.width, base.height, t->layout.count - t->lod, level - t->lod,
                                unsigned(t->format), t->data + mip.offset, mip.pitch, mip.rows, t->uploaded);
    if (FAILED(hr))
        return hr;
    t->pending &= ~(1u << level);
    return S_OK;
}
// Отложенные уровни остаются помеченными до подтверждения загрузки HAL.
static HRESULT preload(Texture *t) {
    if (t->pool == D3DPOOL_SYSTEMMEM || t->locked)
        return D3DERR_INVALIDCALL;
    for (unsigned i = 0; i < t->layout.count; ++i) {
        if (!(t->pending & (1u << i)))
            continue;
        auto hr = upload(t, i);
        if (FAILED(hr))
            return hr;
    }
    return S_OK;
}
// Смена базового размера требует нового ресурса HAL. До перепривязки
// старый экземпляр удерживается самим устройством на прежних слотах.
static HRESULT replaceMipChain(Texture *t, unsigned lod) {
    const unsigned id = unsigned(t - slots);
    if (t->uploaded) {
        const auto hr = command(RD_FREE, id);
        if (FAILED(hr))
            return hr;
        t->uploaded = false;
    }
    t->lod = lod;
    HRESULT hr;
    if (t->type == D3DRTYPE_TEXTURE) {
        t->pending = (1u << t->layout.count) - (1u << lod);
        if (!t->bindings) return S_OK;
        hr = preload(t);
    } else {
        hr = restoreShape(t);
    }
    for (unsigned i = 0; SUCCEEDED(hr) && i < _countof(stages); ++i)
        if (stages[i] == t)
            hr = command(RD_TEXTURE, samplerId(i), id);
    return hr;
}

DWORD setManagedLod(Texture *t, DWORD value) {
    if (t->pool != D3DPOOL_MANAGED)
        return 0;
    const unsigned old = t->lod;
    const unsigned next = value < t->layout.count ? value : t->layout.count - 1;
    if (old == next || t->locked || (t->bindings && rse_block::recording))
        return old;
    // У SetLOD нет HRESULT. При нехватке памяти пытаемся вернуть исходную цепочку.
    if (FAILED(replaceMipChain(t, next)) && t->lod != old)
        replaceMipChain(t, old);
    return old;
}

HRESULT refreshIndexedTextures() {
    for (auto &t : slots) {
        if ((!t.refs && !t.bindings) || !rse_texture::indexed(t.format) || t.pool == D3DPOOL_SYSTEMMEM)
            continue;
        t.pending = (1u << t.layout.count) - 1;
        if (t.bindings) {
            const auto hr = preload(&t);
            if (FAILED(hr))
                return hr;
        }
    }
    return S_OK;
}
static HRESULT WINAPI update(IDirect3DDevice9 *, IDirect3DBaseTexture9 *from, IDirect3DBaseTexture9 *to) {
    auto *src = reinterpret_cast<Texture *>(from), *dst = reinterpret_cast<Texture *>(to);
    if (!src || !dst || src->object.lpVtbl != &textureTable || dst->object.lpVtbl != &textureTable ||
        src->pool != D3DPOOL_SYSTEMMEM || dst->pool != D3DPOOL_DEFAULT || dst->target || src->locked ||
        dst->locked || src->format != dst->format || src->layout.count < dst->layout.count)
        return D3DERR_INVALIDCALL;
    const bool generate = (dst->usage & D3DUSAGE_AUTOGENMIPMAP) != 0;
    const auto start = generate ? 0u : src->layout.count - dst->layout.count;
    const auto &base = src->layout.level[start];
    if (base.width != dst->layout.level[0].width || base.height != dst->layout.level[0].height ||
        (!generate && src->layout.bytes - base.offset != dst->layout.bytes))
        return D3DERR_INVALIDCALL;
    for (unsigned i = 0; i < dst->layout.count; ++i) {
        if (!(src->pending & (1u << (start + i))) && dst->uploaded)
            continue;
        const auto &m = dst->layout.level[i];
        __movsb(dst->data + m.offset, src->data + base.offset + m.offset, m.bytes());
        dst->pending |= 1u << i;
    }
    auto hr = preload(dst);
    if (SUCCEEDED(hr))
        src->pending &= generate ? ~1u : (1u << start) - 1;
    return hr;
}
static HRESULT WINAPI evict(IDirect3DDevice9 *) {
    if (inScene())
        return D3DERR_INVALIDCALL;
    for (auto &t : slots) {
        if (!t.refs || t.locked || t.bindings || !t.uploaded || t.type != D3DRTYPE_TEXTURE ||
            t.pool != D3DPOOL_MANAGED)
            continue;
        auto hr = command(RD_FREE, unsigned(&t - slots));
        if (FAILED(hr))
            return hr;
        t.uploaded = false;
        t.pending = (1u << t.layout.count) - 1;
    }
    return S_OK;
}
static HRESULT WINAPI create(IDirect3DDevice9 *, UINT w, UINT h, UINT levels, DWORD usage, D3DFORMAT format,
                             D3DPOOL pool, IDirect3DTexture9 **out, HANDLE *shared) {
    if (!out)
        return D3DERR_INVALIDCALL;
    *out = nullptr;
    rse_texture::Layout layout;
    __stosb(reinterpret_cast<BYTE *>(&layout), 0, sizeof(layout));
    const bool generate = (usage & D3DUSAGE_AUTOGENMIPMAP) != 0;
    if (generate && (levels > 1 || pool == D3DPOOL_SYSTEMMEM))
        return D3DERR_INVALIDCALL;
    if (generate && !rse_texture::targetFormat(format)) {
        if (usage != D3DUSAGE_AUTOGENMIPMAP) return D3DERR_NOTAVAILABLE;
        usage = 0;
    }
    const bool automatic = (usage & D3DUSAGE_AUTOGENMIPMAP) != 0;
    const DWORD baseUsage = usage & ~D3DUSAGE_AUTOGENMIPMAP;
    const bool target = baseUsage == D3DUSAGE_RENDERTARGET && pool == D3DPOOL_DEFAULT && (levels == 1 || automatic) &&
                        rse_texture::targetFormat(format);
    const bool ordinary =
        !baseUsage && (pool == D3DPOOL_MANAGED || pool == D3DPOOL_SYSTEMMEM || pool == D3DPOOL_DEFAULT);
    const bool dynamic = !automatic && usage == D3DUSAGE_DYNAMIC && pool == D3DPOOL_DEFAULT;
    if (!layout.init(w, h, automatic ? 1 : levels, format) || shared || (!target && !ordinary && !dynamic))
        return D3DERR_NOTAVAILABLE;
    unsigned bytes = layout.bytes;
    unsigned cost = residentBytes(layout, format);
    if (automatic) {
        rse_texture::Layout chain;
        if (!chain.init(w, h, 0, format)) return D3DERR_INVALIDCALL;
        cost = chain.bytes;
    }
    if (resourceBytes + cost > (64u << 20))
        return D3DERR_OUTOFVIDEOMEMORY;
    for (unsigned i = 1; i < _countof(slots); ++i) {
        auto &t = slots[i];
        if (t.refs || t.bindings)
            continue;
        if (target) {
            HRESULT hr = automatic ? command(RD_AUTOGEN_CREATE, i, w, h, format, usage)
                                   : command(RD_TARGET_CREATE, i, w, h, format);
            if (FAILED(hr))
                return hr;
            t.data = nullptr;
        } else {
            const unsigned border = borderBytes(layout);
            auto *memory = static_cast<BYTE *>(VirtualAlloc(nullptr, bytes + 2 * border,
                                                           MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
            if (!memory)
                return E_OUTOFMEMORY;
            t.data = memory + border;
        }
        t.type = D3DRTYPE_TEXTURE;
        t.pool = pool;
        t.usage = usage;
        t.pending = target ? 0 : (1u << layout.count) - 1;
        t.lod = t.priority = 0;
        t.target = target;
        t.layout = layout;
        t.format = format;
        t.refs = 1;
        retainDevice();
        t.object.lpVtbl = &textureTable;
        t.locked = t.readOnly = 0;
        t.uploaded = target;
        t.autoFilter = automatic ? D3DTEXF_LINEAR : D3DTEXF_NONE;
        if (automatic && !target) {
            const auto hr = ensureAutoMip(&t);
            if (FAILED(hr)) {
                VirtualFree(t.data - borderBytes(layout), 0, MEM_RELEASE);
                t.data = nullptr;
                t.refs = 0;
                releaseDevice();
                return hr;
            }
        }
        resourceBytes += cost;
        *out = &t.object;
        return S_OK;
    }
    return D3DERR_OUTOFVIDEOMEMORY;
}
static void collect(Texture *t) {
    if (!t || t->refs || t->bindings)
        return;
    metadata::clear(t);
    if (t->uploaded)
        command(RD_FREE, unsigned(t - slots));
    if (t->data)
        VirtualFree(t->data - (t->type == D3DRTYPE_TEXTURE ? borderBytes(t->layout) : 0), 0, MEM_RELEASE);
    if (t->usage & D3DUSAGE_AUTOGENMIPMAP) {
        rse_texture::Layout chain;
        const auto &base = t->layout.level[0];
        chain.init(base.width, base.height, 0, t->format);
        resourceBytes -= chain.bytes;
    } else {
        resourceBytes -= residentBytes(t->layout,t->format);
    }
}
void bindTexture(Texture *&old, Texture *next) {
    if (old == next)
        return;
    if (old) {
        --old->bindings;
        collect(old);
    }
    old = next;
    if (next)
        ++next->bindings;
}
void resetTextures() {
    unbindTarget();
    for (unsigned i = 0; i < _countof(stages); ++i) {
        if (!stages[i])
            continue;
        command(RD_TEXTURE, samplerId(i), 0);
        bindTexture(stages[i], nullptr);
    }
}
static ULONG WINAPI release(IDirect3DTexture9 *obj) {
    auto *t = texture(obj);
    const auto refs = --t->refs;
    if (!refs) {
        collect(t);
        releaseDevice();
    }
    return refs;
}
HRESULT lockTextureArea(IDirect3DTexture9 *obj, UINT level, D3DLOCKED_RECT *out, const RECT *r,
                        DWORD flags, bool internalCopy) {
    auto *t = texture(obj);
    if (level >= t->layout.count || !out || (t->locked & (1u << level)) || t->target ||
        (!internalCopy && t->pool == D3DPOOL_DEFAULT && t->usage != D3DUSAGE_DYNAMIC) ||
        ((flags & D3DLOCK_DISCARD) &&
         (t->usage != D3DUSAGE_DYNAMIC || r || level || (flags & D3DLOCK_READONLY))))
        return D3DERR_INVALIDCALL;
    const auto &mip = t->layout.level[level];
    const auto block = t->layout.block;
    unsigned offset = mip.offset;
    if (r) {
        if (r->left < 0 || r->top < 0 || r->left >= r->right || r->top >= r->bottom ||
            unsigned(r->right) > mip.width || unsigned(r->bottom) > mip.height || r->left % block ||
            r->top % block || (unsigned(r->right) != mip.width && r->right % block) ||
            (unsigned(r->bottom) != mip.height && r->bottom % block))
            return D3DERR_INVALIDCALL;
        offset += (r->top / block) * mip.pitch + (r->left / block) * t->layout.element;
    }
    const unsigned bit = 1u << level;
    t->locked |= bit;
    if (flags & D3DLOCK_READONLY)
        t->readOnly |= bit;
    out->Pitch = mip.pitch;
    out->pBits = t->data + offset;
    return S_OK;
}
void initTextures() {
    initTexturePalettes();
    initShapes();
    deviceTable.CreateTexture = create;
    deviceTable.UpdateTexture = update;
    deviceTable.EvictManagedResources = evict;
    deviceTable.SetTexture = [](IDirect3DDevice9 *, DWORD id, IDirect3DBaseTexture9 *base) {
        const auto stage = samplerIndex(id);
        if (stage >= _countof(stages))
            return D3DERR_INVALIDCALL;
        auto *t = reinterpret_cast<Texture *>(base);
        if (t && (t <= slots || t >= slots + _countof(slots) || !t->refs || t->locked ||
                  t->pool == D3DPOOL_SYSTEMMEM))
            return D3DERR_INVALIDCALL;
        if (auto *block = rse_block::recording) {
            block->stages |= 1u << stage;
            block->set(block->textures[stage], base);
            return S_OK;
        }
        if (!base) {
            auto hr = command(RD_TEXTURE, id, 0);
            if (SUCCEEDED(hr))
                bindTexture(stages[stage], nullptr);
            return hr;
        }
        if (t->pending) {
            HRESULT hr = preload(t);
            if (FAILED(hr))
                return hr;
        }
        auto hr = command(RD_TEXTURE, id, unsigned(t - slots));
        if (SUCCEEDED(hr))
            bindTexture(stages[stage], t);
        return hr;
    };
    deviceTable.GetTexture = [](IDirect3DDevice9 *, DWORD id, IDirect3DBaseTexture9 **out) {
        const auto stage = samplerIndex(id);
        if (!out || stage >= _countof(stages))
            return D3DERR_INVALIDCALL;
        auto *t = stages[stage];
        if (t)
            textureTable.AddRef(&t->object);
        *out = reinterpret_cast<IDirect3DBaseTexture9 *>(t);
        return S_OK;
    };
    auto &v = textureTable;
    v.QueryInterface = [](IDirect3DTexture9 *t, REFIID id, void **out) {
        if (id == __uuidof(IDirect3DBaseTexture9) || id == __uuidof(IDirect3DResource9))
            return query(t, __uuidof(IDirect3DTexture9), out);
        return query(t, id, out);
    };
    v.AddRef = [](IDirect3DTexture9 *t) {
        if (!texture(t)->refs)
            retainDevice();
        return ++texture(t)->refs;
    };
    v.Release = release;
    metadata::connect<IDirect3DTexture9>(v);
    v.GetDevice = [](IDirect3DTexture9 *, IDirect3DDevice9 **out) {
        if (!out)
            return D3DERR_INVALIDCALL;
        *out = retainDevice();
        return S_OK;
    };
    v.GetType = [](IDirect3DTexture9 *) { return D3DRTYPE_TEXTURE; };
    v.GetPriority = [](IDirect3DTexture9 *obj) { return DWORD(texture(obj)->priority); };
    v.SetPriority = [](IDirect3DTexture9 *obj, DWORD priority) {
        auto *t = texture(obj);
        DWORD old = t->priority;
        t->priority = priority;
        return old;
    };
    initAutoMip();
    v.SetLOD = [](IDirect3DTexture9 *obj, DWORD value) { return setManagedLod(texture(obj), value); };
    v.GetLOD = [](IDirect3DTexture9 *obj) { return DWORD(texture(obj)->lod); };
    v.PreLoad = [](IDirect3DTexture9 *obj) { preload(texture(obj)); };
    v.AddDirtyRect = [](IDirect3DTexture9 *obj, const RECT *r) {
        auto *t = texture(obj);
        const auto &m = t->layout.level[0];
        if (t->locked || t->pool == D3DPOOL_DEFAULT ||
            (r && (r->left < 0 || r->top < 0 || r->left >= r->right || r->top >= r->bottom ||
                   unsigned(r->right) > m.width || unsigned(r->bottom) > m.height)))
            return D3DERR_INVALIDCALL;
        t->pending = (1u << t->layout.count) - 1;
        return t->bindings ? preload(t) : S_OK;
    };
    v.GetLevelCount = [](IDirect3DTexture9 *obj) { return DWORD(texture(obj)->layout.count); };
    v.GetLevelDesc = [](IDirect3DTexture9 *obj, UINT level, D3DSURFACE_DESC *d) {
        if (!d || level >= texture(obj)->layout.count)
            return D3DERR_INVALIDCALL;
        auto *t = texture(obj);
        *d = {t->format,
              D3DRTYPE_SURFACE,
              t->usage,
              t->pool,
              D3DMULTISAMPLE_NONE,
              0,
              t->layout.level[level].width,
              t->layout.level[level].height};
        return S_OK;
    };
    v.LockRect = [](IDirect3DTexture9 *obj, UINT level, D3DLOCKED_RECT *out, const RECT *r, DWORD flags) {
        return lockTextureArea(obj, level, out, r, flags, false);
    };
    v.UnlockRect = [](IDirect3DTexture9 *obj, UINT level) {
        auto *t = texture(obj);
        if (level >= t->layout.count || !(t->locked & (1u << level)))
            return D3DERR_INVALIDCALL;
        const unsigned bit = 1u << level;
        t->locked &= ~bit;
        if (t->readOnly & bit) {
            t->readOnly &= ~bit;
            return S_OK;
        }
        t->pending |= 1u << level;
        return t->pool == D3DPOOL_SYSTEMMEM ? S_OK : upload(t, level);
    };
}
