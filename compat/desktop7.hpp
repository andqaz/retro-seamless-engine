/**
 * Оконный вывод DirectDraw 7 для экранов шире игрового поля.
 * Системная первичная поверхность сохраняет разрешение рабочего стола.
 * Кадр рисуется в локальную цель HAL и переносится без масштабирования.
 */
#pragma once
namespace desktop7 {
static HWND window{};
static DWORD width{},height{};
static IDirectDrawSurface7 *back{};
static HWND bars[2]{};

/// Рассчитывает поля по рабочему разрешению основного монитора.
static void place() {
    int left=(GetSystemMetrics(SM_CXSCREEN)-int(width))/2;
    int top=(GetSystemMetrics(SM_CYSCREEN)-int(height))/2;
    if (!window || left<0 || top<0) return;
    SetWindowLongW(window,GWL_STYLE,WS_POPUP|WS_VISIBLE);
    SetWindowPos(window,HWND_TOP,left,top,width,height,SWP_NOACTIVATE|SWP_FRAMECHANGED);
    WNDCLASSW wc{};
    wc.lpfnWndProc=DefWindowProcW;
    wc.hInstance=GetModuleHandleW(nullptr);
    wc.hbrBackground=static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
    wc.lpszClassName=L"RseBlackBar";
    if (!RegisterClassW(&wc) && GetLastError()!=ERROR_CLASS_ALREADY_EXISTS) return;
    for (int i=0;i<2;i++) {
        if (!left) break;
        if (!IsWindow(bars[i]))
            bars[i]=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE,wc.lpszClassName,L"",
                WS_POPUP,0,0,0,0,window,nullptr,GetModuleHandleW(nullptr),nullptr);
        SetWindowPos(bars[i],HWND_TOP,i ? left+width : 0,0,left,GetSystemMetrics(SM_CYSCREEN),
                     SWP_SHOWWINDOW|SWP_NOACTIVATE);
    }
}
static HRESULT WINAPI cooperative(IDirectDraw7 *d, HWND w,DWORD flags) {
    if (!(flags & DDSCL_EXCLUSIVE)) return original->SetCooperativeLevel(d,w,flags);
    window=w;
    return original->SetCooperativeLevel(d,w,DDSCL_NORMAL|DDSCL_FPUSETUP);
}
static HRESULT WINAPI display(IDirectDraw7 *,DWORD w,DWORD h,DWORD bits,DWORD,DWORD) {
    if (!w || !h || bits!=32 || w>DWORD(GetSystemMetrics(SM_CXSCREEN)) || h>DWORD(GetSystemMetrics(SM_CYSCREEN)))
        return DDERR_UNSUPPORTEDMODE;
    width=w;
    height=h;
    place();
    rse::mode("Desktop7",w,h,S_OK);
    return S_OK;
}
static HRESULT WINAPI attached(IDirectDrawSurface7 *s, DDSCAPS2 *caps, IDirectDrawSurface7 **out) {
    if (back && caps && out && (caps->dwCaps & DDSCAPS_BACKBUFFER)) {
        back->lpVtbl->AddRef(back);
        *out=back;
        return DD_OK;
    }
    return surface->GetAttachedSurface(s,caps,out);
}
static ULONG WINAPI release(IDirectDrawSurface7 *s) {
    auto count=surface->Release(s);
    if (!count && back) {
        back->lpVtbl->Release(back);
        back=nullptr;
        for (auto &bar:bars) {
            if (IsWindow(bar)) DestroyWindow(bar);
            bar=nullptr;
        }
    }
    return count;
}
static HRESULT WINAPI show(IDirectDrawSurface7 *s, IDirectDrawSurface7 *target,DWORD) {
    if (!back || (target && target!=back)) return DDERR_INVALIDPARAMS;
    RECT client{};
    if (!GetClientRect(window,&client)) return DDERR_SURFACELOST;
    if (client.right!=LONG(width) || client.bottom!=LONG(height)) place();
    POINT origin{};
    ClientToScreen(window,&origin);
    RECT dest{origin.x,origin.y,origin.x+LONG(width),origin.y+LONG(height)};
    // Подготавливаем доступ к готовой поверхности до границы кадра.
    // В оконном режиме системный Blt может ждать несколько развёрток DWM.
    HDC src{}, dst=GetDC(window);
    const bool ready=dst && SUCCEEDED(back->lpVtbl->GetDC(back,&src));
    rse::clock().wait();
    const bool copied=ready && BitBlt(dst,0,0,width,height,src,0,0,SRCCOPY);
    if (ready) back->lpVtbl->ReleaseDC(back,src);
    if (dst) ReleaseDC(window,dst);
    auto hr=copied ? DD_OK : surface->Blt(s,&dest,back,nullptr,DDBLT_WAIT,nullptr);
    if (SUCCEEDED(hr)) rse::clock().finish();
    return hr;
}
static HRESULT allocate(IDirectDraw7 *d, IDirectDrawSurface7 **out) {
    if (!width || !height || back) return DDERR_INVALIDPARAMS;
    DDSURFACEDESC2 spec{};
    spec.dwSize=sizeof(spec);
    spec.dwFlags=DDSD_CAPS|DDSD_WIDTH|DDSD_HEIGHT;
    spec.dwWidth=width;
    spec.dwHeight=height;
    spec.ddsCaps.dwCaps=DDSCAPS_3DDEVICE|DDSCAPS_OFFSCREENPLAIN|DDSCAPS_VIDEOMEMORY;
    auto hr=original->CreateSurface(d,&spec,&back,nullptr);
    if (FAILED(hr)) return hr;
    spec={};
    spec.dwSize=sizeof(spec);
    spec.dwFlags=DDSD_CAPS;
    spec.ddsCaps.dwCaps=DDSCAPS_PRIMARYSURFACE;
    hr=original->CreateSurface(d,&spec,out,nullptr);
    IDirectDrawClipper *clip{};
    if (SUCCEEDED(hr)) hr=original->CreateClipper(d,0,&clip,nullptr);
    if (SUCCEEDED(hr)) hr=clip->lpVtbl->SetHWnd(clip,0,window);
    if (SUCCEEDED(hr)) hr=(*out)->lpVtbl->SetClipper(*out,clip);
    if (clip) clip->lpVtbl->Release(clip);
    if (FAILED(hr)) {
        back->lpVtbl->Release(back);
        back=nullptr;
        if (*out) (*out)->lpVtbl->Release(*out);
        *out=nullptr;
    }
    return hr;
}
}
