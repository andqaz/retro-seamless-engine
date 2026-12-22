/**
 * Источники света Direct3D 1–3. У каждого видового окна своя таблица
 * слотов. Обновление подключённого источника сразу передаётся в HAL.
 * Обратная ссылка на окно не владеет им, поэтому цикла COM нет.
 */
#include "legacy7.hpp"
namespace rse7 {
using L = IDirect3DLight;
struct Light {
    ULONG refs;
    Face<L> api;
    D3DLIGHT2 data;
    View *view;
    unsigned index;
    HRESULT query(REFIID id, void **out) {
        return id == unknown || id == IID_IDirect3DLight ? expose(api, this, out) : E_NOINTERFACE;
    }
    void close() { view = nullptr; }
};
namespace {
HRESULT install(unsigned i, const D3DLIGHT2 &a) {
    if (!(a.dwFlags & D3DLIGHT_ACTIVE))
        return send(RD_ENABLE_LIGHT, i, 0);
    D3DLIGHT7 l;
    __stosb(reinterpret_cast<BYTE *>(&l), 0, sizeof(l));
    l.dltType = a.dltType;
    l.dcvDiffuse = a.dcvColor;
    if (!(a.dwFlags & D3DLIGHT_NO_SPECULAR))
        l.dcvSpecular = a.dcvColor;
    l.dvPosition = a.dvPosition;
    l.dvDirection = a.dvDirection;
    l.dvRange = a.dvRange;
    l.dvFalloff = a.dvFalloff;
    l.dvAttenuation0 = a.dvAttenuation0;
    l.dvAttenuation1 = a.dvAttenuation1;
    l.dvAttenuation2 = a.dvAttenuation2;
    l.dvTheta = a.dvTheta;
    l.dvPhi = a.dvPhi;
    auto hr = write(RD_LIGHT, i, &l);
    return FAILED(hr) ? hr : send(RD_ENABLE_LIGHT, i, 1);
}
template <class A, class V> void connect() {
    table<A>.CreateLight = [](A *, L **out, IUnknown *outer) {
        if (!out || outer)
            return DDERR_INVALIDPARAMS;
        *out = nullptr;
        auto *l = allocate<Light>();
        if (!l)
            return E_OUTOFMEMORY;
        l->data.dwSize = sizeof(l->data);
        l->data.dltType = D3DLIGHT_DIRECTIONAL;
        l->data.dvDirection.z = 1;
        return l->query(IID_IDirect3DLight, reinterpret_cast<void **>(out));
    };
    auto &v = table<V>;
    v.AddLight = [](V *p, L *obj) {
        if (!obj || obj->lpVtbl != &table<L>)
            return DDERR_INVALIDPARAMS;
        auto *view = owner<View>(p);
        auto *l = owner<Light>(obj);
        if (l->view)
            return DDERR_INVALIDPARAMS;
        for (unsigned i = 0; i < maxLights; ++i) {
            if (view->lights[i])
                continue;
            if (currentView(view)) {
                auto hr = install(i, l->data);
                if (FAILED(hr))
                    return hr;
            }
            view->lights[i] = l;
            l->index = i;
            l->view = view;
            ++l->refs;
            return DD_OK;
        }
        return DDERR_OUTOFMEMORY;
    };
    v.DeleteLight = [](V *p, L *obj) {
        if (!obj || obj->lpVtbl != &table<L>)
            return DDERR_INVALIDPARAMS;
        auto *view = owner<View>(p);
        auto *l = owner<Light>(obj);
        if (l->view != view)
            return DDERR_NOTFOUND;
        if (currentView(view)) {
            auto hr = send(RD_ENABLE_LIGHT, l->index, 0);
            if (FAILED(hr))
                return hr;
        }
        view->lights[l->index] = nullptr;
        l->view = nullptr;
        drop(l);
        return DD_OK;
    };
    v.NextLight = [](V *p, L *start, L **out, DWORD mode) {
        if (!out)
            return DDERR_INVALIDPARAMS;
        *out = nullptr;
        auto *view = owner<View>(p);
        unsigned first = 0;
        if (mode == D3DNEXT_NEXT) {
            if (!start || start->lpVtbl != &table<L> || owner<Light>(start)->view != view)
                return DDERR_INVALIDPARAMS;
            first = owner<Light>(start)->index + 1;
        } else if (mode != D3DNEXT_HEAD && mode != D3DNEXT_TAIL)
            return DDERR_INVALIDPARAMS;
        for (unsigned i = first; i < maxLights; ++i) {
            auto *l = view->lights[mode == D3DNEXT_TAIL ? maxLights - 1 - i : i];
            if (l)
                return l->query(IID_IDirect3DLight, reinterpret_cast<void **>(out));
        }
        return DDERR_NOTFOUND;
    };
}
} // namespace
HRESULT activateLights(View *v, bool enabled) {
    for (unsigned i = 0; i < maxLights; ++i) {
        if (!v->lights[i])
            continue;
        auto hr = enabled ? install(i, v->lights[i]->data) : send(RD_ENABLE_LIGHT, i, 0);
        if (FAILED(hr)) {
            if (enabled)
                activateLights(v, false);
            return hr;
        }
    }
    return DD_OK;
}
void releaseLights(View *v) {
    for (auto *l : v->lights)
        if (l) {
            l->view = nullptr;
            drop(l);
        }
}
void initLights() {
    auto &t = init<L, Light>();
    t.Initialize = [](L *, IDirect3D *) { return DDERR_ALREADYINITIALIZED; };
    t.SetLight = [](L *p, D3DLIGHT *src) {
        if (!src || (src->dwSize != sizeof(D3DLIGHT) && src->dwSize != sizeof(D3DLIGHT2)) ||
            src->dltType < D3DLIGHT_POINT || src->dltType > D3DLIGHT_DIRECTIONAL)
            return DDERR_INVALIDPARAMS;
        auto *l = owner<Light>(p);
        D3DLIGHT2 next;
        next.dwFlags = D3DLIGHT_ACTIVE;
        __movsb(reinterpret_cast<BYTE *>(&next), reinterpret_cast<BYTE *>(src), src->dwSize);
        if (currentView(l->view)) {
            auto hr = install(l->index, next);
            if (FAILED(hr))
                return hr;
        }
        l->data = next;
        return DD_OK;
    };
    t.GetLight = [](L *p, D3DLIGHT *out) {
        if (!out || (out->dwSize != sizeof(D3DLIGHT) && out->dwSize != sizeof(D3DLIGHT2)))
            return DDERR_INVALIDPARAMS;
        auto size = out->dwSize;
        __movsb(reinterpret_cast<BYTE *>(out), reinterpret_cast<BYTE *>(&owner<Light>(p)->data), size);
        out->dwSize = size;
        return DD_OK;
    };
    connect<IDirect3D, IDirect3DViewport>();
    connect<IDirect3D2, IDirect3DViewport2>();
    connect<IDirect3D3, IDirect3DViewport3>();
}
} // namespace rse7