/**
 * Читает BGRA-текстуры RSE с учётом шага строки и сохраняет их через WIC.
 * Пара публикуется переименованием каталога только после записи обоих PNG.
 */
#define NOMINMAX
#include "frame_pair.hpp"
#include <wincodec.h>
#include <winrt/base.h>
#include <vector>
#include <fstream>
#pragma comment(lib,"windowscodecs.lib")

namespace {
using namespace winrt;
namespace fs=std::filesystem;
struct Pixels {
    UINT width,height;
    std::vector<BYTE> data;
};
Pixels readPixels(ID3D11DeviceContext* context,ID3D11Texture2D* texture) {
    D3D11_TEXTURE2D_DESC desc{};
    texture->GetDesc(&desc);
    if(desc.Format!=DXGI_FORMAT_B8G8R8A8_UNORM || desc.Width>8192 || desc.Height>8192)
        throw hresult_invalid_argument();
    desc.Usage=D3D11_USAGE_STAGING;
    desc.BindFlags=desc.MiscFlags=0;
    desc.MipLevels=1;
    desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    com_ptr<ID3D11Device> device;
    context->GetDevice(device.put());
    com_ptr<ID3D11Texture2D> staging;
    check_hresult(device->CreateTexture2D(&desc,nullptr,staging.put()));
    context->CopySubresourceRegion(staging.get(),0,0,0,0,texture,0,nullptr);
    Pixels image{desc.Width,desc.Height,std::vector<BYTE>(desc.Width*desc.Height*4)};
    D3D11_MAPPED_SUBRESOURCE mapped{};
    check_hresult(context->Map(staging.get(),0,D3D11_MAP_READ,0,&mapped));
    for(UINT y=0;y<desc.Height;++y)
        memcpy(image.data.data()+y*desc.Width*4,static_cast<BYTE*>(mapped.pData)+mapped.RowPitch*y,desc.Width*4);
    context->Unmap(staging.get(),0);
    return image;
}

void png(IWICImagingFactory* factory,const fs::path& path,Pixels& image) {
    com_ptr<IWICStream> stream;
    check_hresult(factory->CreateStream(stream.put()));
    check_hresult(stream->InitializeFromFilename(path.c_str(),GENERIC_WRITE));
    com_ptr<IWICBitmapEncoder> encoder;
    check_hresult(factory->CreateEncoder(GUID_ContainerFormatPng,nullptr,encoder.put()));
    check_hresult(encoder->Initialize(stream.get(),WICBitmapEncoderNoCache));
    com_ptr<IWICBitmapFrameEncode> frame;
    check_hresult(encoder->CreateNewFrame(frame.put(),nullptr));
    check_hresult(frame->Initialize(nullptr));
    check_hresult(frame->SetSize(image.width,image.height));
    auto format=GUID_WICPixelFormat32bppBGRA;
    check_hresult(frame->SetPixelFormat(&format));
    if(format!=GUID_WICPixelFormat32bppBGRA) throw hresult_error(E_FAIL);
    for(size_t i=3;i<image.data.size();i+=4) image.data[i]=255;
    check_hresult(frame->WritePixels(image.height,image.width*4,UINT(image.data.size()),image.data.data()));
    check_hresult(frame->Commit());
    check_hresult(encoder->Commit());
}

void publish(const fs::path& directory,const std::string& caption,Pixels& before,Pixels& after) {
    // Пропускаем полностью чёрные кадры загрузки или недоступного эксклюзивного вывода.
    bool content=false;
    for(size_t i=0;i<before.data.size();i+=4)
        if(before.data[i] || before.data[i+1] || before.data[i+2]) { content=true; break; }
    if(!content) throw hresult_error(E_FAIL);
    SYSTEMTIME t{};
    GetLocalTime(&t);
    wchar_t stamp[64]{};
    swprintf_s(stamp,L"%04d-%02d-%02d %02d-%02d-%02d-%03d",t.wYear,t.wMonth,t.wDay,t.wHour,t.wMinute,t.wSecond,t.wMilliseconds);
    auto temp=directory/(std::wstring(stamp)+L".pending");
    if(!fs::create_directories(temp)) throw hresult_error(E_FAIL);
    try {
        auto factory=create_instance<IWICImagingFactory>(CLSID_WICImagingFactory);
        png(factory.get(),temp/L"before.png",before);
        png(factory.get(),temp/L"after.png",after);
        std::ofstream info(temp/L"settings.txt");
        info<<before.width<<" x "<<before.height<<"  |  "<<caption;
        info.close();
        if(!info) throw hresult_error(E_FAIL);
        fs::rename(temp,directory/stamp);
    } catch(...) {
        std::error_code ec;
        for(auto file:{L"before.png",L"after.png",L"settings.txt"}) fs::remove(temp/file,ec);
        fs::remove(temp,ec);
        throw;
    }
}
}

bool rse::hasFrameContent(ID3D11Device* device,ID3D11Texture2D* texture,const D3D11_BOX& area) {
    D3D11_TEXTURE2D_DESC desc{};
    texture->GetDesc(&desc);
    if(area.right>desc.Width || area.bottom>desc.Height || area.left>=area.right || area.top>=area.bottom)
        return false;
    desc.Width=area.right-area.left;
    desc.Height=3;
    desc.Usage=D3D11_USAGE_STAGING;
    desc.BindFlags=desc.MiscFlags=0;
    desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    com_ptr<ID3D11Texture2D> sample;
    check_hresult(device->CreateTexture2D(&desc,nullptr,sample.put()));
    com_ptr<ID3D11DeviceContext> context;
    device->GetImmediateContext(context.put());
    for(UINT i=0;i<3;++i) {
        UINT y=area.top+(area.bottom-area.top)*(i+1)/4;
        D3D11_BOX row{area.left,y,0,area.right,y+1,1};
        context->CopySubresourceRegion(sample.get(),0,0,i,0,texture,0,&row);
    }
    D3D11_MAPPED_SUBRESOURCE mapped{};
    check_hresult(context->Map(sample.get(),0,D3D11_MAP_READ,0,&mapped));
    bool content=false;
    for(UINT y=0;y<3 && !content;++y) {
        auto row=static_cast<const BYTE*>(mapped.pData)+y*mapped.RowPitch;
        for(UINT x=0;x<desc.Width*4;x+=4) {
            if(row[x] || row[x+1] || row[x+2]) { content=true; break; }
        }
    }
    context->Unmap(sample.get(),0);
    return content;
}

void rse::FramePair::save(ID3D11DeviceContext* context,ID3D11Texture2D* original,ID3D11Texture2D* enhanced,
                          fs::path directory,std::string caption) {
    if(pending.valid()) return;
    auto before=readPixels(context,original);
    auto after=readPixels(context,enhanced);
    pending=std::async(std::launch::async,[directory,caption,before=std::move(before),after=std::move(after)]() mutable {
        winrt::init_apartment();
        try { publish(directory,caption,before,after); }
        catch(...) { winrt::uninit_apartment(); throw; }
        winrt::uninit_apartment();
    });
}

bool rse::FramePair::finish(bool wait) {
    if(!pending.valid() || (!wait && pending.wait_for(std::chrono::milliseconds(0))!=std::future_status::ready)) return false;
    pending.get();
    return true;
}
