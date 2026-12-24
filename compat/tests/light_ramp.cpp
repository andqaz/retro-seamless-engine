/**
 * Проверка тональной кривой общего шейдера RSE на GPU.
 * Пропускает нейтральный градиент через штатный D3D11-проход без захвата рабочего стола.
 * Контролирует уровни чёрного и белого, порядок полутонов и отключение коррекции.
 */
#define NOMINMAX
#include "../enhance/d3d11.hpp"
#include <array>
#include <vector>
#include <cstdio>
#include <stdexcept>

namespace {
using namespace winrt;
constexpr unsigned width=1024, height=256;

void checkRamp(ID3D11Device* device, HWND window, float strength,bool generated=false) {
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width=width;
    desc.Height=height;
    desc.ArraySize=desc.SampleDesc.Count=desc.MipLevels=1;
    desc.Format=DXGI_FORMAT_B8G8R8A8_UNORM;
    std::vector<unsigned> data(width*height);
    for(unsigned i=0;i<data.size();++i)data[i]=0xff000000u+0x010101u*((i%width)/4);
    D3D11_SUBRESOURCE_DATA input{data.data(),width*4,0};
    com_ptr<ID3D11Texture2D> source,readback;
    check_hresult(device->CreateTexture2D(&desc,&input,source.put()));
    desc.Usage=D3D11_USAGE_STAGING;
    desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    check_hresult(device->CreateTexture2D(&desc,nullptr,readback.put()));

    rse::enhance::Output output(device,window,width,height,0,0,0,generated?.24f:0.f,strength,false,0,0,.8f*strength,0,1);
    std::array<int,256> levels{};
    output.draw(source.get(),{0,0,0,width,height,1},[&](ID3D11DeviceContext* ctx,auto*,auto* after){
        ctx->CopyResource(readback.get(),after);
        D3D11_MAPPED_SUBRESOURCE map{};
        check_hresult(ctx->Map(readback.get(),0,D3D11_MAP_READ,0,&map));
        auto row=static_cast<const BYTE*>(map.pData)+map.RowPitch*(height/2);
        for(int i=0;i<256;++i)levels[i]=row[i*16+8];
        ctx->Unmap(readback.get(),0);
    });
    if(generated && !output.usedNeural())throw std::runtime_error("Generator unavailable");
    int worst=0;
    for(int i=0;i<256;++i) {
        if(!strength && levels[i]!=i)throw std::runtime_error("Disabled pass changed ramp");
        if(i>0)worst=std::max(worst,levels[i-1]-levels[i]);
    }
    printf("light %.2f: black %d, 32 -> %d, 128 -> %d, white %d, max inversion %d\n",
           strength,levels[0],levels[32],levels[128],levels[255],worst);
    if(generated) {
        for(int i=0;i<256;++i)
            if(std::abs(levels[i]-i)>5)throw std::runtime_error("Neutral ramp drift");
    }
    if(levels[0] || levels[255]!=255 || worst>1 || (strength>0 && levels[32]<32))
        throw std::runtime_error("Invalid shadow response");
}

// На однородном нейтральном приёмнике изменение цвета возможно только
// из-за света за пределами измеряемой области. Смена источника без смены
// контекста проверяет также возврат к исходному кадру без шлейфа.
void checkTint(ID3D11Device* device, HWND window,bool generated) {
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width=width;
    desc.Height=height;
    desc.ArraySize=desc.SampleDesc.Count=desc.MipLevels=1;
    desc.Format=DXGI_FORMAT_B8G8R8A8_UNORM;
    com_ptr<ID3D11Texture2D> source,readback;
    com_ptr<ID3D11DeviceContext> context;
    device->GetImmediateContext(context.put());
    check_hresult(device->CreateTexture2D(&desc,nullptr,source.put()));
    desc.Usage=D3D11_USAGE_STAGING;
    desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    check_hresult(device->CreateTexture2D(&desc,nullptr,readback.put()));
    rse::enhance::Output output(device,window,width,height,0,0,0,generated?.24f:0.f,.36f,false,0,0,.80f,0,1);
    std::vector<unsigned> data(width*height);
    int first=0;
    for(int side:{-1,0,1,-2,-1}) {
        if(!generated && side==-2)continue;
        std::fill(data.begin(),data.end(),0xff555555u);
        for(unsigned y=0;y<height;++y) {
            auto dst=data.begin()+y*width+width/2;
            if(side<0)std::fill(dst-96,dst-32,0xffffae60u);
            // Та же лампа, но на полпути к приёмнику появилась тёмная перегородка.
            if(side==-2)std::fill(dst-28,dst-8,0xff111111u);
            if(side>0)std::fill(dst+32,dst+96,0xff60aeffu);
        }
        context->UpdateSubresource(source.get(),0,nullptr,data.data(),width*4,0);
        int delta=0;
        output.draw(source.get(),{0,0,0,width,height,1},[&](auto* ctx,auto*,auto* after){
            ctx->CopyResource(readback.get(),after);
            D3D11_MAPPED_SUBRESOURCE map{};
            check_hresult(ctx->Map(readback.get(),0,D3D11_MAP_READ,0,&map));
            auto pixel=static_cast<const BYTE*>(map.pData)+map.RowPitch*(height/2)+4*(width/2);
            delta=pixel[2]-pixel[0];
            ctx->Unmap(readback.get(),0);
        });
        printf("source %d, neutral receiver R-B %d\n",side,delta);
        if(side==-2) {
            if(std::abs(delta)>=first)throw std::runtime_error("Occluded source leaked through divider");
            continue;
        }
        if((!side && delta) || (side && side*delta>=0))throw std::runtime_error("Reflected light mismatch");
        if(side==-1) {
            if(first && delta!=first)throw std::runtime_error("Residual color");
            first=delta;
        }
    }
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
    for(float strength:{0.f,.36f,1.f})checkRamp(gpu.get(),window,strength);
    checkRamp(gpu.get(),window,.36f,true);
    checkTint(gpu.get(),window,false);
    checkTint(gpu.get(),window,true);
    DestroyWindow(window);
    return 0;
} catch(const winrt::hresult_error& e) {
    fwprintf(stderr,L"%s\n",e.message().c_str());
    return 2;
} catch(const std::exception& e) {
    fprintf(stderr,"%s\n",e.what());
    return 1;
}
