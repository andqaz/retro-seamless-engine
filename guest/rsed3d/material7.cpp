/**
 * Материалы и состояния освещения Direct3D 1–3. Дескриптор с поколением
 * отделён от адреса объекта COM. Цвет фона используется командами Clear
 * видового окна, освещение и туман передаются в аппаратный конвейер HAL.
 */
#include "legacy7.hpp"
namespace rse7 {
namespace {
struct Material;
Material *materials[256];
DWORD generation;
struct Material {
    ULONG refs;
    Face<IDirect3DMaterial> m;
    Face<IDirect3DMaterial2> m2;
    Face<IDirect3DMaterial3> m3;
    D3DMATERIAL data;
    Draw *draw;
    DWORD id;
    HRESULT query(REFIID iid, void **out) {
        if (iid == unknown || iid == IID_IDirect3DMaterial)
            return expose(m, this, out);
        if (iid == IID_IDirect3DMaterial2)
            return expose(m2, this, out);
        if (iid == IID_IDirect3DMaterial3)
            return expose(m3, this, out);
        return E_NOINTERFACE;
    }
    void close() {
        materials[id % _countof(materials)] = nullptr;
        if (active && active->material == id)
            active->material = 0;
        drop(draw);
    }
};
Material *find(DWORD id) {
    auto *m = materials[id % _countof(materials)];
    return m && m->id == id ? m : nullptr;
}
HRESULT applyMaterial(const D3DMATERIAL &data) {
    D3DMATERIAL7 m;
    m.diffuse = data.diffuse;
    m.ambient = data.ambient;
    m.specular = data.specular;
    m.emissive = data.emissive;
    m.power = data.power;
    return write(RD_MATERIAL, 0, &m);
}
DWORD stateKey(D3DLIGHTSTATETYPE key) {
    switch (key) {
    case D3DLIGHTSTATE_AMBIENT:
        return D3DRENDERSTATE_AMBIENT;
    case D3DLIGHTSTATE_FOGMODE:
        return D3DRENDERSTATE_FOGVERTEXMODE;
    case D3DLIGHTSTATE_FOGSTART:
        return D3DRENDERSTATE_FOGSTART;
    case D3DLIGHTSTATE_FOGEND:
        return D3DRENDERSTATE_FOGEND;
    case D3DLIGHTSTATE_FOGDENSITY:
        return D3DRENDERSTATE_FOGDENSITY;
    case D3DLIGHTSTATE_COLORVERTEX:
        return D3DRENDERSTATE_COLORVERTEX;
    default:
        return 0;
    }
}
template <class A, class M, class D, class V> void connect(REFIID iid) {
    static auto *id = &iid;
    table<A>.CreateMaterial = [](A *p, M **out, IUnknown *outer) {
        if (!out || outer)
            return DDERR_INVALIDPARAMS;
        *out = nullptr;
        for (unsigned i = 1; i < _countof(materials); ++i) {
            if (materials[i])
                continue;
            auto *obj = allocate<Material>();
            if (!obj)
                return E_OUTOFMEMORY;
            obj->draw = owner<Draw>(p);
            ++obj->draw->refs;
            obj->id = ++generation * 256 + i;
            obj->data.dwSize = sizeof(obj->data);
            materials[i] = obj;
            return obj->query(*id, reinterpret_cast<void **>(out));
        }
        return E_OUTOFMEMORY;
    };
    auto &v = init<M, Material>();
    v.SetMaterial = [](M *p, D3DMATERIAL *data) {
        if (!data || data->dwSize != sizeof(*data))
            return DDERR_INVALIDPARAMS;
        auto *m = owner<Material>(p);
        if (active && active->material == m->id) {
            auto hr = applyMaterial(*data);
            if (FAILED(hr))
                return hr;
        }
        m->data = *data;
        return DD_OK;
    };
    v.GetMaterial = [](M *p, D3DMATERIAL *data) {
        if (!data || data->dwSize != sizeof(*data))
            return DDERR_INVALIDPARAMS;
        *data = owner<Material>(p)->data;
        return DD_OK;
    };
    v.GetHandle = [](M *p, D *dev, DWORD *out) {
        auto *m = owner<Material>(p);
        if (!out || !dev || dev->lpVtbl != &table<D> || owner<Device>(dev)->target->draw != m->draw)
            return DDERR_INVALIDPARAMS;
        *out = m->id;
        return DD_OK;
    };
    table<V>.SetBackground = [](V *p, DWORD h) {
        if (h && !find(h))
            return DDERR_INVALIDPARAMS;
        owner<View>(p)->background = h;
        return DD_OK;
    };
    table<V>.GetBackground = [](V *p, DWORD *h, BOOL *valid) {
        if (!h || !valid)
            return DDERR_INVALIDPARAMS;
        auto *m = find(owner<View>(p)->background);
        *valid = m != nullptr;
        *h = m ? m->id : 0;
        return DD_OK;
    };
    if constexpr (!std::is_same_v<D, IDirect3DDevice>) {
        table<D>.SetLightState = [](D *p, D3DLIGHTSTATETYPE key, DWORD value) {
            return lightState(owner<Device>(p), key, value, true);
        };
        table<D>.GetLightState = [](D *p, D3DLIGHTSTATETYPE key, DWORD *out) {
            if (!out)
                return DDERR_INVALIDPARAMS;
            if (key == D3DLIGHTSTATE_MATERIAL)
                *out = owner<Device>(p)->material;
            else if (key == D3DLIGHTSTATE_COLORMODEL)
                *out = D3DCOLOR_RGB;
            else if (auto k = stateKey(key))
                return read(RD_RENDER, k, out);
            else
                return DDERR_INVALIDPARAMS;
            return DD_OK;
        };
    }
}
unsigned channel(float x) {
    return !(x > 0) ? 0u : x >= 1 ? 255u : unsigned(_mm_cvttss_si32(_mm_set_ss(x * 255.f + .5f)));
}
} // namespace
DWORD backgroundColor(View *v) {
    auto *m = find(v->background);
    if (!m)
        return 0;
    const auto &c = m->data.diffuse;
    return (channel(c.a) << 24) | (channel(c.r) << 16) | (channel(c.g) << 8) | channel(c.b);
}
HRESULT lightState(Device *d, D3DLIGHTSTATETYPE key, DWORD value, bool apply) {
    if (key == D3DLIGHTSTATE_MATERIAL) {
        auto *m = find(value);
        if (!m || m->draw != d->target->draw)
            return DDERR_INVALIDPARAMS;
        if (!apply)
            return DD_OK;
        auto hr = applyMaterial(m->data);
        if (SUCCEEDED(hr))
            d->material = value;
        return hr;
    }
    if (key == D3DLIGHTSTATE_COLORMODEL)
        return value == D3DCOLOR_RGB ? DD_OK : DDERR_UNSUPPORTED;
    auto k = stateKey(key);
    if (!k)
        return DDERR_INVALIDPARAMS;
    return apply ? send(RD_RENDER, k, value) : DD_OK;
}
void initMaterials() {
    connect<IDirect3D, IDirect3DMaterial, IDirect3DDevice, IDirect3DViewport>(IID_IDirect3DMaterial);
    connect<IDirect3D2, IDirect3DMaterial2, IDirect3DDevice2, IDirect3DViewport2>(IID_IDirect3DMaterial2);
    connect<IDirect3D3, IDirect3DMaterial3, IDirect3DDevice3, IDirect3DViewport3>(IID_IDirect3DMaterial3);
}
} // namespace rse7