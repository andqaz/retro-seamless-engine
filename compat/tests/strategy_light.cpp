/**
 * Регрессия локальных источников RTS на Direct3D 11.
 * Проверяет реальный шейдер RSE на двух направлениях луча и открытом огне.
 */
#define NOMINMAX
#include "../enhance/d3d11.hpp"
#include <array>
#include <vector>
#include <cstdio>
#include <stdexcept>

namespace {
using namespace winrt;
constexpr unsigned width=512, height=512;

/// Сравнивает свет по обе стороны источника и проверяет неизменность панели.
void checkSource(ID3D11Device* device, HWND window, int direction) {
    constexpr int center=256;
    const int radius=direction?5:18;
    std::vector<unsigned> data(width*height);
    for(int y=-center;y<center;++y)for(int x=-center;x<center;++x){
        unsigned color=x*direction>0?0xff6c6c6c:0xff383838;
        if(x*x+y*y<radius*radius)color=direction?0xffffffff:0xffff9c1d;
        data[(y+center)*width+x+center]=color;
    }
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width=width;
    desc.Height=height;
    desc.ArraySize=desc.SampleDesc.Count=desc.MipLevels=1;
    desc.Format=DXGI_FORMAT_B8G8R8A8_UNORM;
    D3D11_SUBRESOURCE_DATA input{data.data(),width*4,0};
    com_ptr<ID3D11Texture2D> source,readback;
    check_hresult(device->CreateTexture2D(&desc,&input,source.put()));
    desc.Usage=D3D11_USAGE_STAGING;
    desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    check_hresult(device->CreateTexture2D(&desc,nullptr,readback.put()));

    rse::enhance::Output output(device,window,width,height,0,.25f,.30f,0,.36f,false,0,.40f,.48f,.58f,1,true,2);
    output.draw(source.get(),{0,0,0,width,height,1},[&](auto* context,auto*,auto* after){
        context->CopyResource(readback.get(),after);
        D3D11_MAPPED_SUBRESOURCE mapped{};
        check_hresult(context->Map(readback.get(),0,D3D11_MAP_READ,0,&mapped));
        int left=0,right=0;
        bool changed=false;
        for(unsigned y=0;y<height;++y){
            auto row=reinterpret_cast<const unsigned*>(static_cast<const char*>(mapped.pData)+y*mapped.RowPitch);
            for(unsigned x=0;x<width;++x){
                const auto original=data[y*width+x];
                if(y>=390 && row[x]!=original)changed=true;
                if(y<250 || y>=262)continue;
                const int delta=int((row[x]>>16)&255)-int((original>>16)&255);
                if(x>=228 && x<248)left+=delta;
                if(x>=264 && x<284)right+=delta;
            }
        }
        context->Unmap(readback.get(),0);
        if(changed || (direction<0 && left<=2*right) || (direction>0 && right<=2*left) ||
           (!direction && (left<=0 || right<=0)))throw std::runtime_error("Unexpected RTS illumination");
    });
}
}

/// Возвращает ненулевой код при ошибке D3D11 или нарушении границ яркости.
int main() try {
    winrt::init_apartment();
    winrt::com_ptr<ID3D11Device> gpu;
    winrt::check_hresult(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,
        D3D11_CREATE_DEVICE_BGRA_SUPPORT,nullptr,0,D3D11_SDK_VERSION,gpu.put(),nullptr,nullptr));
    auto window=CreateWindowW(L"STATIC",L"RSE ramp",WS_POPUP,0,0,width,height,nullptr,nullptr,GetModuleHandle(nullptr),nullptr);
    winrt::check_bool(window!=nullptr);
    for(int direction:{-1,0,1})checkSource(gpu.get(),window,direction);
    DestroyWindow(window);
    return 0;
} catch(const winrt::hresult_error& e) {
    fwprintf(stderr,L"%s\n",e.message().c_str());
    return 2;
} catch(const std::exception& e) {
    fprintf(stderr,"%s\n",e.what());
    return 1;
}
