/**
 * Диагностика динамического света в нативном HAL D3D9Ex.
 * Плоский эталон отличается от контрольной сцены только буфером глубины.
 * Выполняется в скрытом окне без загрузки игры или записи профилей.
 */
#include <cstdio>
#define RSE_SHADER_DIAGNOSTICS
#include "../enhance/d3d9.hpp"
#include <array>
#include <stdexcept>

namespace {
using Microsoft::WRL::ComPtr;
using namespace rse::enhance;
constexpr int extent=512;

void check(HRESULT hr) {
    if(FAILED(hr)) {
        printf("HRESULT %08lx\n",static_cast<unsigned long>(hr));
        throw std::runtime_error("D3D9 test failed");
    }
}

std::array<float,2> measure(IDirect3DDevice9* device,Pass9& pass,int side,bool raised) {
    check(device->Clear(0,nullptr,D3DCLEAR_TARGET|D3DCLEAR_ZBUFFER,0xff555555,.5f,0));
    if(std::abs(side)==2){
        for(int i:{-1,1}){
            D3DRECT area{i<0?160:288,128,i<0?224:352,384};
            check(device->Clear(1,&area,D3DCLEAR_TARGET,i*side<0?0xffffa61f:0xff1fbdff,.5f,0));
        }
    }else if(side) {
        D3DRECT light{side<0?96:288,128,side<0?224:416,384};
        check(device->Clear(1,&light,D3DCLEAR_TARGET,0xffffe8c7,.5f,0));
    }
    if(raised) {
        D3DRECT barrier{252,160,260,352};
        check(device->Clear(1,&barrier,D3DCLEAR_ZBUFFER,0,.445f,0));
    }
    Settings settings{};
    settings.geometry=1;
    settings.atmosphere=.8f;
    settings.light=.36f;
    check(pass.process(device,settings));
    if(pass.features()!=3)throw std::runtime_error("No pyramid or depth");
    ComPtr<IDirect3DSurface9> back,copy;
    check(device->GetBackBuffer(0,0,D3DBACKBUFFER_TYPE_MONO,&back));
    check(device->CreateOffscreenPlainSurface(extent,extent,D3DFMT_X8R8G8B8,D3DPOOL_SYSTEMMEM,&copy,nullptr));
    check(device->GetRenderTargetData(back.Get(),copy.Get()));
    D3DLOCKED_RECT map{};
    check(copy->LockRect(&map,nullptr,D3DLOCK_READONLY));
    std::array<float,2> result{};
    for(int y=224;y<288;y++) {
        auto row=static_cast<const BYTE*>(map.pBits)+y*map.Pitch;
        for(int i=0;i<8;++i) {
            for(int j=0;j<2;++j){
                auto rgb=row+4*(242+i+j*20);
                result[j]+=(std::abs(side)==2?float(rgb[2])-rgb[0]:float(rgb[1]))/512.f;
            }
        }
    }
    check(copy->UnlockRect());
    return result;
}
}

/// Возвращает 2 при отсутствии INTZ и 1 при ошибке направления или отрисовки.
int main() try {
    auto window=CreateWindowW(L"STATIC",L"RSE 9Ex",WS_POPUP,0,0,extent,extent,nullptr,nullptr,GetModuleHandle(nullptr),nullptr);
    if(!window)return 1;
    ComPtr<IDirect3D9Ex> api;
    check(Direct3DCreate9Ex(D3D_SDK_VERSION,&api));
    D3DPRESENT_PARAMETERS pp{};
    pp.Windowed=TRUE;
    pp.BackBufferWidth=pp.BackBufferHeight=extent;
    pp.BackBufferFormat=D3DFMT_X8R8G8B8;
    pp.SwapEffect=D3DSWAPEFFECT_DISCARD;
    pp.hDeviceWindow=window;
    ComPtr<IDirect3DDevice9Ex> device;
    check(api->CreateDeviceEx(0,D3DDEVTYPE_HAL,window,D3DCREATE_HARDWARE_VERTEXPROCESSING,&pp,nullptr,&device));
    if(!attachDepth9(device.Get(),extent,extent))return 2;
    Pass9 pass;
    for(int side:{-1,0,1}) {
        auto base=measure(device.Get(),pass,side,false);
        auto raised=measure(device.Get(),pass,side,true);
        float left=base[0]-raised[0],right=base[1]-raised[1];
        printf("source %d | shadow left %.3f right %.3f\n",side,left,right);
        if(side && side*(left-right)<.5f)throw std::runtime_error("Shadow direction");
        if(!side && std::abs(left-right)>.5f)throw std::runtime_error("Ambient light bias");
    }
    if(depthLightingEnabled())for(int side:{2,-2}){
        auto flat=measure(device.Get(),pass,side,false);
        auto raised=measure(device.Get(),pass,side,true);
        float left=raised[0]-flat[0],right=raised[1]-flat[1];
        printf("Opposing lamps %d: R-B change %.2f / %.2f\n",side,left,right);
        if(left*side<1.f || right*side> -1.f)throw std::runtime_error("Lamp colour lost");
    }
    return 0;
} catch(const std::exception& e) {
    fprintf(stderr,"%s\n",e.what());
    return 1;
}
