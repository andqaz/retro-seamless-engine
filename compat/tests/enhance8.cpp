/**
 * Проверяет проход ps_1_1 на реальном D3D8 HAL в скрытом окне.
 * Цвет читается до Present, поэтому тест не зависит от видимости рабочего стола.
 */
#define CINTERFACE
#include "../frame_clock.hpp"
#define WINBOOL BOOL
#define __MSABI_LONG(value) value##L
#pragma warning(push)
#pragma warning(disable:4201)
#include <d3d8.h>
#pragma warning(pop)
#include <initializer_list>
#include "../enhance/d3d8.hpp"
#include "pass_timing.hpp"
#include "material8_test.hpp"

/// Возвращает false при отказе HAL, потере состояния или неизменном цвете.
bool verify8(HWND window,unsigned width,unsigned height) {
    auto module=rse::systemModule(L"d3d8.dll");
    auto create=reinterpret_cast<decltype(&Direct3DCreate8)>(GetProcAddress(module,"Direct3DCreate8"));
    auto api=create?create(D3D_SDK_VERSION):nullptr;
    if(!api) return false;
    D3DPRESENT_PARAMETERS pp{};
    pp.Windowed=TRUE;
    pp.BackBufferWidth=width;
    pp.BackBufferHeight=height;
    pp.BackBufferFormat=D3DFMT_X8R8G8B8;
    pp.SwapEffect=D3DSWAPEFFECT_DISCARD;
    pp.hDeviceWindow=window;
    IDirect3DDevice8* d{};
    auto hr=api->lpVtbl->CreateDevice(api,0,D3DDEVTYPE_HAL,window,D3DCREATE_SOFTWARE_VERTEXPROCESSING,&pp,&d);
    if(FAILED(hr)) return false;
    auto v=d->lpVtbl;
    if(width==128 && !verifyMaterials8(d)){v->Release(d);api->lpVtbl->Release(api);return false;}
    v->Clear(d,0,nullptr,D3DCLEAR_TARGET,0xff804020,1,0);
    v->SetRenderState(d,D3DRS_ALPHABLENDENABLE,TRUE);
    rse::enhance::Pass8 pass;
    hr=pass.process(d,{.5f,1,0});
    DWORD blend{};
    v->GetRenderState(d,D3DRS_ALPHABLENDENABLE,&blend);
    IDirect3DSurface8 *back{},*image{};
    if(SUCCEEDED(hr)) hr=v->GetBackBuffer(d,0,D3DBACKBUFFER_TYPE_MONO,&back);
    if(SUCCEEDED(hr)) hr=v->CreateImageSurface(d,width,height,pp.BackBufferFormat,&image);
    if(SUCCEEDED(hr)) hr=v->CopyRects(d,back,nullptr,0,image,nullptr);
    D3DLOCKED_RECT lock{};
    if(SUCCEEDED(hr)) hr=image->lpVtbl->LockRect(image,&lock,nullptr,D3DLOCK_READONLY);
    unsigned rgb{};
    if(SUCCEEDED(hr)) {
        rgb=*static_cast<unsigned*>(lock.pBits)&0xffffff;
        image->lpVtbl->UnlockRect(image);
    }
    std::printf("D3D8 hr=%08lx rgb=%06x blend=%lu\n",hr,rgb,blend);
    if(SUCCEEDED(hr) && width>128) {
        bool ok=rse::test::passTiming("D3D8",width,height,
            [&]{ return pass.process(d,{.08f,.10f,0})==S_OK; },
            [&]{
                if(FAILED(v->CopyRects(d,back,nullptr,0,image,nullptr))) return false;
                if(FAILED(image->lpVtbl->LockRect(image,&lock,nullptr,D3DLOCK_READONLY))) return false;
                return SUCCEEDED(image->lpVtbl->UnlockRect(image));
            });
        hr=ok?v->GetRenderState(d,D3DRS_ALPHABLENDENABLE,&blend):E_FAIL;
    }
    if(image) image->lpVtbl->Release(image);
    if(back) back->lpVtbl->Release(back);
    pass.clear(d);
    v->Release(d);
    api->lpVtbl->Release(api);
    return SUCCEEDED(hr) && (rgb>>16)>128 && (rgb&255)<32 && blend;
}
