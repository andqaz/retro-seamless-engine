/**
 * Объекты IDirect3DViewport первых трёх версий. Преобразуют координаты
 * в область HAL и сохраняют привязку к одному устройству без цикла COM.
 */
#include "legacy7.hpp"
namespace rse7 {
HRESULT View::query(REFIID id, void **out) {
    if (id == unknown || id == IID_IDirect3DViewport)
        return expose(v, this, out);
    if (id == IID_IDirect3DViewport2)
        return expose(v2, this, out);
    if (id == IID_IDirect3DViewport3)
        return expose(v3, this, out);
    return E_NOINTERFACE;
}
void View::close() {
    releaseLights(this);
    device = nullptr;
}
HRESULT createView(REFIID id, void **out) {
    if (!out)
        return DDERR_INVALIDPARAMS;
    *out = nullptr;
    auto *view = allocate<View>();
    if (!view)
        return E_OUTOFMEMORY;
    view->refs = 1;
    auto hr = view->query(id, out);
    drop(view);
    return hr;
}
HRESULT selectView(Device *d, View *next) {
    if (next && next->device != d)
        return DDERR_INVALIDPARAMS;
    auto *old = d->view;
    if (old == next)
        return next ? setArea(d, &next->area) : DD_OK;
    D3DVIEWPORT7 previous;
    auto hr = read(RD_VIEWPORT, 0, &previous);
    if (FAILED(hr)) return hr;
    hr = old ? activateLights(old, false) : DD_OK;
    if (SUCCEEDED(hr) && next) {
        hr = setArea(d, &next->area);
        if (SUCCEEDED(hr))
            hr = activateLights(next, true);
    }
    if (FAILED(hr)) {
        // Если часть новой конфигурации отклонена, возвращаем прежнюю область и свет.
        const auto restored = setArea(d, &previous);
        if (FAILED(restored))
            return restored;
        if (old) {
            const auto lights = activateLights(old, true);
            if (FAILED(lights))
                return lights;
        }
        return hr;
    }
    d->view = next;
    return DD_OK;
}
namespace {
bool fits(Device *d, const D3DVIEWPORT7 &area) {
    return area.dwWidth <= d->target->width && area.dwHeight <= d->target->height &&
           area.dwX <= d->target->width - area.dwWidth && area.dwY <= d->target->height - area.dwHeight;
}
HRESULT clearView(View *v, DWORD flags, DWORD color, float z, DWORD stencil, DWORD n, D3DRECT *rects) {
    auto *d = v->device;
    if (!d)
        return DDERR_UNSUPPORTED;
    D3DVIEWPORT7 saved;
    auto hr = read(RD_VIEWPORT, 0, &saved);
    if (FAILED(hr)) return hr;
    hr = setArea(d, &v->area);
    if (FAILED(hr))
        return hr;
    hr = clear(flags, color, z, stencil, n, rects);
    const auto restore = setArea(d, &saved);
    return FAILED(hr) ? hr : restore;
}
template <class A> HRESULT set(View *v, A *a) {
    if (!a || a->dwSize != sizeof(*a) || !a->dwWidth || !a->dwHeight)
        return DDERR_INVALIDPARAMS;
    D3DVIEWPORT7 next{a->dwX, a->dwY, a->dwWidth, a->dwHeight, a->dvMinZ, a->dvMaxZ};
    if (v->device && !fits(v->device, next))
        return DDERR_INVALIDPARAMS;
    if (currentView(v)) {
        auto hr = setArea(v->device, &next);
        if (FAILED(hr))
            return hr;
    }
    v->area = next;
    return DD_OK;
}
template <class A> HRESULT get(View *v, A *a) {
    if (!a || a->dwSize != sizeof(*a))
        return DDERR_INVALIDPARAMS;
    *a = {};
    a->dwSize = sizeof(*a);
    a->dwX = v->area.dwX;
    a->dwY = v->area.dwY;
    a->dwWidth = v->area.dwWidth;
    a->dwHeight = v->area.dwHeight;
    a->dvMinZ = v->area.dvMinZ;
    a->dvMaxZ = v->area.dvMaxZ;
    if constexpr (std::is_same_v<A, D3DVIEWPORT>) {
        a->dvScaleX = a->dwWidth * .5f;
        a->dvScaleY = a->dwHeight * .5f;
        a->dvMaxX = a->dvMaxY = 1;
    } else {
        a->dvClipX = -1;
        a->dvClipY = 1;
        a->dvClipWidth = a->dvClipHeight = 2;
    }
    return DD_OK;
}
template <class T, class D> void connect(REFIID id) {
    auto &v = init<T, View>();
    static auto *iid = &id;
    v.SetViewport = [](T *p, D3DVIEWPORT *a) { return set(owner<View>(p), a); };
    v.GetViewport = [](T *p, D3DVIEWPORT *a) { return get(owner<View>(p), a); };
    v.Clear = [](T *p, DWORD count, D3DRECT *rects, DWORD flags) {
        return clearView(owner<View>(p), flags, backgroundColor(owner<View>(p)), 1, 0, count, rects);
    };
    auto &d = table<D>;
    d.AddViewport = [](D *p, T *obj) {
        auto *dev = owner<Device>(p);
        if (!obj || obj->lpVtbl != &table<T>)
            return DDERR_INVALIDPARAMS;
        auto *a = owner<View>(obj);
        if (a->device || (a->area.dwWidth && !fits(dev, a->area)))
            return DDERR_INVALIDPARAMS;
        if (!a->area.dwWidth) {
            const auto result = read(RD_VIEWPORT, 0, &a->area);
            if (FAILED(result)) return result;
        }
        a->device = dev;
        if (!dev->view) {
            auto hr = selectView(dev, a);
            if (FAILED(hr)) {
                a->device = nullptr;
                return hr;
            }
        }
        auto **tail = &dev->views;
        while (*tail)
            tail = &(*tail)->next;
        *tail = a;
        ++a->refs;
        return DD_OK;
    };
    d.NextViewport = [](D *p, T *start, T **out, DWORD mode) {
        if (!out)
            return DDERR_INVALIDPARAMS;
        *out = nullptr;
        auto *dev = owner<Device>(p);
        auto *item = dev->views;
        if (mode == D3DNEXT_NEXT) {
            if (!start || start->lpVtbl != &table<T> || owner<View>(start)->device != dev)
                return DDERR_INVALIDPARAMS;
            item = owner<View>(start)->next;
        } else if (mode == D3DNEXT_TAIL) {
            while (item && item->next)
                item = item->next;
        } else if (mode != D3DNEXT_HEAD)
            return DDERR_INVALIDPARAMS;
        return item ? item->query(*iid, reinterpret_cast<void **>(out)) : D3DERR_NOVIEWPORTS;
    };
    d.DeleteViewport = [](D *p, T *obj) {
        auto *dev = owner<Device>(p);
        if (!obj || obj->lpVtbl != &table<T> || owner<View>(obj)->device != dev)
            return DDERR_INVALIDPARAMS;
        auto *a = owner<View>(obj);
        auto **link = &dev->views;
        while (*link && *link != a)
            link = &(*link)->next;
        if (!*link)
            return DDERR_NOTFOUND;
        if (dev->view == a) {
            auto hr = selectView(dev, nullptr);
            if (FAILED(hr))
                return hr;
        }
        *link = a->next;
        a->next = nullptr;
        a->device = nullptr;
        drop(a);
        return DD_OK;
    };
    if constexpr (!std::is_same_v<T, IDirect3DViewport>) {
        v.SetViewport2 = [](T *p, D3DVIEWPORT2 *a) { return set(owner<View>(p), a); };
        v.GetViewport2 = [](T *p, D3DVIEWPORT2 *a) { return get(owner<View>(p), a); };
        d.GetCurrentViewport = [](D *p, T **out) {
            auto *a = owner<Device>(p)->view;
            if (!out)
                return DDERR_INVALIDPARAMS;
            *out = nullptr;
            if (!a)
                return D3DERR_NOCURRENTVIEWPORT;
            return a->query(*iid, reinterpret_cast<void **>(out));
        };
        d.SetCurrentViewport = [](D *p, T *obj) {
            auto *dev = owner<Device>(p);
            if (!obj || obj->lpVtbl != &table<T>)
                return DDERR_INVALIDPARAMS;
            return selectView(dev, owner<View>(obj));
        };
    }
}
} // namespace
void initViews() {
    connect<IDirect3DViewport, IDirect3DDevice>(IID_IDirect3DViewport);
    connect<IDirect3DViewport2, IDirect3DDevice2>(IID_IDirect3DViewport2);
    connect<IDirect3DViewport3, IDirect3DDevice3>(IID_IDirect3DViewport3);
    table<IDirect3DViewport3>.Clear2 = [](IDirect3DViewport3 *p, DWORD n, D3DRECT *rects, DWORD flags,
                                          DWORD color, float z, DWORD stencil) {
        return clearView(owner<View>(p), flags, color, z, stencil, n, rects);
    };
}
} // namespace rse7
