/**
 * Проверка стабильности обработки на небольших сдвигах игрового кадра.
 * Сравнивает совпадающие области вывода D3D11, исключая границу захвата.
 * На входе пути к исходным PNG. Код 1 означает нестабильность или ошибку GPU.
 */
#define NOMINMAX
#include "../enhance/d3d11.hpp"
#include "frame_source.hpp"
#include <cstdio>
#include <stdexcept>
#pragma comment(lib,"windowscodecs.lib")

namespace {
using namespace winrt;
void checkMotion(ID3D11Device* device,HWND window,const wchar_t* file) {
    UINT w{},h{};
    auto frame=rse::test::frameSource(device,file,w,h);
    if(w<384 || h<384)throw std::invalid_argument("Frame too small");
    w-=16;h-=16;
    rse::enhance::Output pass(device,window,w,h,.12f,.25f,.30f,.24f,.36f,false,.14f,.4f,.8f,.58f,2);
    D3D11_TEXTURE2D_DESC desc{};
    frame->GetDesc(&desc);
    desc.Width=w;
    desc.Height=h;
    desc.BindFlags=0;
    desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    desc.Usage=D3D11_USAGE_STAGING;
    com_ptr<ID3D11Texture2D> staging;
    check_hresult(device->CreateTexture2D(&desc,nullptr,staging.put()));
    std::vector<BYTE> baseline(size_t(w)*h*4);
    double worst=0;
    unsigned temporal=0;
    for(UINT shift:{0u,1u,2u,5u,8u,11u,16u}) {
        pass.draw(frame.get(),{shift,shift,0,w+shift,h+shift,1},[&](auto* ctx,auto*,auto* output){
            ctx->CopyResource(staging.get(),output);
            D3D11_MAPPED_SUBRESOURCE map{};
            check_hresult(ctx->Map(staging.get(),0,D3D11_MAP_READ,0,&map));
            uint64_t error=0,count=0;
            for(UINT y=0;y<h;++y){
                const auto row=static_cast<const BYTE*>(map.pData)+size_t(y)*map.RowPitch;
                if(!shift) {
                    memcpy(baseline.data()+size_t(y)*w*4,row,w*4);
                } else if(y>=96 && y+shift+96<h) {
                    for(UINT x=96;x+shift+96<w;x+=2) {
                        auto original=&baseline[(size_t(y+shift)*w+x+shift)*4];
                        for(int k=0;k<3;++k)error+=std::abs(int(row[4*x+k])-original[k]);
                        count+=3;
                    }
                }
            }
            ctx->Unmap(staging.get(),0);
            if(count)worst=std::max(worst,double(error)/count);
        });
        if(!pass.usedNeural())throw std::runtime_error("Neural pass inactive");
        temporal+=pass.usedTemporal();
    }
    std::printf("%ls worst mean error %.3f of 255, temporal %u/6\n",file,worst,temporal);
    if(!temporal || worst>2.)throw std::runtime_error("Motion check failed");
}
}

/// Запускает серию сдвигов для каждого контрольного кадра на аппаратном устройстве.
int wmain(int argc,wchar_t** argv) try {
    if(argc<2)return 2;
    init_apartment();
    com_ptr<ID3D11Device> device;
    check_hresult(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,D3D11_CREATE_DEVICE_BGRA_SUPPORT,
        nullptr,0,D3D11_SDK_VERSION,device.put(),nullptr,nullptr));
    auto window=CreateWindowW(L"STATIC",L"RSE motion",WS_POPUP,0,0,640,480,nullptr,nullptr,GetModuleHandle(nullptr),nullptr);
    check_bool(window!=nullptr);
    for(int i=1;i<argc;++i)checkMotion(device.get(),window,argv[i]);
    DestroyWindow(window);
    return 0;
} catch(const std::exception& e) {
    std::fprintf(stderr,"%s\n",e.what());
    return 1;
} catch(const winrt::hresult_error& e) {
    std::fwprintf(stderr,L"%ls\n",e.message().c_str());
    return 1;
}
