/**
 * Объект отсечения DirectDraw 1–7. GDI объединяет перекрытия прямоугольников
 * в непересекающиеся полосы для Blt и оверлея. Снимок области принадлежит
 * объекту до следующего обновления, ссылки на поверхности не удерживаются.
 */
#include "legacy7.hpp"

namespace rse7 {
namespace {
using Api = IDirectDrawClipper;
struct Region {
    HRGN value = CreateRectRgn(0, 0, 0, 0);
    ~Region() { if (value) DeleteObject(value); }
};

struct Clipper {
    ULONG refs;
    Face<Api> client;
    HWND window;
    HRGN region;
    RGNDATA *cache;
    bool modified;

    HRESULT query(REFIID id, void **out) {
        if (id != IID_IDirectDrawClipper && id != unknown)
            return E_NOINTERFACE;
        return expose(client, this, out);
    }
    void close() {
        if (region) DeleteObject(region);
        if (cache) HeapFree(GetProcessHeap(), 0, cache);
        cache = nullptr;
        region = nullptr;
    }
    void replace(Region &next) {
        if (region && EqualRgn(region, next.value)) return;
        close();
        region = next.value;
        next.value = nullptr;
        modified = true;
    }

    HRESULT refresh() {
        if (!window) return DD_OK;
        RECT clientArea{};
        POINT origin{};
        if (!GetClientRect(window, &clientArea) || !ClientToScreen(window, &origin))
            return DDERR_NOHWND;
        Region next;
        if (!next.value) return E_OUTOFMEMORY;
        if (IsWindowVisible(window) && !IsIconic(window)) {
            HDC dc = GetDCEx(window, nullptr, DCX_CACHE | DCX_CLIPSIBLINGS | DCX_CLIPCHILDREN);
            if (!dc) return DDERR_NOHWND;
            // У Win9x системная область задана относительно DC, у NT — экрана.
            using ReadRegion = int (WINAPI *)(HDC, HRGN, int);
            const auto read = reinterpret_cast<ReadRegion>(
                GetProcAddress(GetModuleHandleA("GDI32.DLL"), "GetRandomRgn"));
            bool ok = read && read(dc, next.value, SYSRGN) == 1;
#pragma warning(suppress : 4996) // Нужен только признак семейства Win9x.
            if (ok && (GetVersion() & 0x80000000u))
                ok = OffsetRgn(next.value, origin.x, origin.y) != ERROR;
            if (!ok) {
                RECT bounds{};
                const auto kind = GetClipBox(dc, &bounds);
                ok = kind == NULLREGION || kind == SIMPLEREGION;
                if (ok) {
                    OffsetRect(&bounds, origin.x, origin.y);
                    ok = SetRectRgn(next.value, bounds.left, bounds.top, bounds.right, bounds.bottom) != FALSE;
                }
            }
            ReleaseDC(window, dc);
            if (!ok) return DDERR_INVALIDCLIPLIST;
        }
        replace(next);
        return DD_OK;
    }

    HRESULT snapshot(const RGNDATA **out) {
        const auto hr = refresh();
        if (FAILED(hr)) return hr;
        if (!region) return DDERR_NOCLIPLIST;
        if (!cache) {
            const auto bytes = GetRegionData(region, 0, nullptr);
            if (!bytes) return DDERR_INVALIDCLIPLIST;
            auto *data = static_cast<RGNDATA *>(HeapAlloc(GetProcessHeap(), 0, bytes));
            if (!data) return E_OUTOFMEMORY;
            if (!GetRegionData(region, bytes, data)) {
                HeapFree(GetProcessHeap(), 0, data);
                return DDERR_INVALIDCLIPLIST;
            }
            cache = data;
        }
        *out = cache;
        return DD_OK;
    }
};

HRESULT WINAPI setList(Api *p, RGNDATA *list, DWORD flags) {
    auto *c = owner<Clipper>(p);
    if (flags) return DDERR_INVALIDPARAMS;
    if (c->window) return DDERR_CLIPPERISUSINGHWND;
    if (!list) {
        c->close();
        c->modified = true;
        return DD_OK;
    }
    const auto &h = list->rdh;
    if (h.dwSize != sizeof(h) || h.iType != RDH_RECTANGLES || h.nCount > 65535 ||
        (h.nRgnSize && h.nRgnSize < h.nCount * sizeof(RECT)))
        return DDERR_INVALIDCLIPLIST;
    Region next, part;
    if (!next.value || !part.value) return E_OUTOFMEMORY;
    const auto *rects = reinterpret_cast<const RECT *>(list->Buffer);
    for (DWORD i = 0; i < h.nCount; ++i) {
        const auto &r = rects[i];
        if (IsRectEmpty(&r) || !SetRectRgn(part.value, r.left, r.top, r.right, r.bottom) ||
            CombineRgn(next.value, next.value, part.value, RGN_OR) == ERROR)
            return DDERR_INVALIDCLIPLIST;
    }
    c->replace(next);
    return DD_OK;
}

HRESULT WINAPI getList(Api *p, RECT *bounds, RGNDATA *out, DWORD *bytes) {
    if (!bytes) return DDERR_INVALIDPARAMS;
    auto *c = owner<Clipper>(p);
    auto hr = c->refresh();
    if (FAILED(hr)) return hr;
    if (!c->region) return DDERR_NOCLIPLIST;
    Region part;
    HRGN result = c->region;
    if (bounds) {
        const auto &r = *bounds;
        if (!part.value || !SetRectRgn(part.value, r.left, r.top, r.right, r.bottom) ||
            CombineRgn(part.value, part.value, result, RGN_AND) == ERROR)
            return DDERR_INVALIDCLIPLIST;
        result = part.value;
    }
    const auto capacity = out ? *bytes : 0;
    *bytes = GetRegionData(result, 0, nullptr);
    if (!*bytes) return DDERR_INVALIDCLIPLIST;
    if (!out) return DD_OK;
    if (capacity < *bytes) return DDERR_REGIONTOOSMALL;
    return GetRegionData(result, capacity, out) ? DD_OK : DDERR_INVALIDCLIPLIST;
}

void setup() {
    auto &v = init<Api, Clipper>();
    v.Initialize = [](Api *, IDirectDraw *, DWORD flags) -> HRESULT {
        return flags ? DDERR_INVALIDPARAMS : DDERR_ALREADYINITIALIZED;
    };
    v.GetClipList = getList;
    v.SetClipList = setList;
    v.SetHWnd = [](Api *p, DWORD flags, HWND window) -> HRESULT {
        if (flags || (window && !IsWindow(window))) return DDERR_INVALIDPARAMS;
        auto *c = owner<Clipper>(p);
        c->close();
        c->window = window;
        c->modified = true;
        return DD_OK;
    };
    v.GetHWnd = [](Api *p, HWND *out) -> HRESULT {
        if (!out) return DDERR_INVALIDPARAMS;
        *out = owner<Clipper>(p)->window;
        return *out ? DD_OK : DDERR_NOHWND;
    };
    v.IsClipListChanged = [](Api *p, BOOL *out) -> HRESULT {
        if (!out) return DDERR_INVALIDPARAMS;
        auto *c = owner<Clipper>(p);
        const auto hr = c->refresh();
        if (FAILED(hr)) return hr;
        *out = c->modified;
        c->modified = false;
        return DD_OK;
    };
}
} // namespace

HRESULT clipList(Surface *s, const RGNDATA **out) {
    *out = nullptr;
    return s->clipper ? owner<Clipper>(s->clipper)->snapshot(out) : DD_OK;
}

HRESULT attachClipper(Surface *s, Api *next) {
    if (next && next->lpVtbl != &table<Api>) return DDERR_INVALIDPARAMS;
    if (next == s->clipper) return DD_OK;
    if (next) next->lpVtbl->AddRef(next);
    auto *old = s->clipper;
    s->clipper = next;
    if (old) old->lpVtbl->Release(old);
    return DD_OK;
}

HRESULT makeClipper(DWORD flags, Api **out, IUnknown *outer) {
    if (!out) return DDERR_INVALIDPARAMS;
    *out = nullptr;
    if (outer || flags) return DDERR_INVALIDPARAMS;
    if (!table<Api>.QueryInterface) setup();
    auto *c = allocate<Clipper>();
    if (!c) return E_OUTOFMEMORY;
    return c->query(IID_IDirectDrawClipper, reinterpret_cast<void **>(out));
}
} // namespace rse7

/// Создаёт независимый COM-объект без захвата графического канала VMM.
extern "C" HRESULT WINAPI DirectDrawCreateClipper(DWORD flags, IDirectDrawClipper **out, IUnknown *outer) {
    return rse7::makeClipper(flags, out, outer);
}
