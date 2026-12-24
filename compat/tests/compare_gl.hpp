/**
 * Инструмент A/B для диагностической сборки WGL. Читает только игровой
 * GL_BACK до и после шейдера выбранного кадра. В обычную DLL не входит.
 */
#pragma once
#include <wincodec.h>
#include <wrl/client.h>
#include <vector>
#pragma comment(lib,"windowscodecs.lib")
#pragma comment(lib,"ole32.lib")

namespace rse::compare {
inline bool capture(HWND window,LPCWSTR name) {
    using Microsoft::WRL::ComPtr;
    RECT size{};
    if(!GetClientRect(window,&size) || size.right<1 || size.bottom<1 ||
        size.right>8192 || size.bottom>8192) return false;
    const UINT w=size.right,h=size.bottom;
    std::vector<BYTE> scan(w*h*3);
    constexpr GLenum keys[]={GL_PACK_ALIGNMENT,GL_PACK_ROW_LENGTH,GL_PACK_SKIP_ROWS,GL_PACK_SKIP_PIXELS};
    GLint saved[4]{},buffer{};
    for(int i=0;i<4;++i)glGetIntegerv(keys[i],saved+i);
    glGetIntegerv(GL_READ_BUFFER,&buffer);
    glReadBuffer(GL_BACK);
    glPixelStorei(GL_PACK_ALIGNMENT,1);
    glPixelStorei(GL_PACK_ROW_LENGTH,0);
    glPixelStorei(GL_PACK_SKIP_ROWS,0);
    glPixelStorei(GL_PACK_SKIP_PIXELS,0);
    glReadPixels(0,0,w,h,GL_BGR_EXT,GL_UNSIGNED_BYTE,scan.data());
    glReadBuffer(buffer);
    for(int i=0;i<4;++i)glPixelStorei(keys[i],saved[i]);
    ComPtr<IWICImagingFactory> factory;
    ComPtr<IWICStream> stream;
    ComPtr<IWICBitmapEncoder> encoder;
    ComPtr<IWICBitmapFrameEncode> frame;
    auto format=GUID_WICPixelFormat24bppBGR;
    if(FAILED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory))) ||
       FAILED(factory->CreateStream(&stream)) || FAILED(stream->InitializeFromFilename(name,GENERIC_WRITE)) ||
       FAILED(factory->CreateEncoder(GUID_ContainerFormatPng,nullptr,&encoder)) ||
       FAILED(encoder->Initialize(stream.Get(),WICBitmapEncoderNoCache)) ||
       FAILED(encoder->CreateNewFrame(&frame,nullptr)) || FAILED(frame->Initialize(nullptr)) ||
       FAILED(frame->SetSize(w,h)) || FAILED(frame->SetPixelFormat(&format)) ||
       format!=GUID_WICPixelFormat24bppBGR) return false;
    for(UINT y=h;y>0;--y)
        if(FAILED(frame->WritePixels(1,3*w,3*w,scan.data()+(y-1)*3*w))) return false;
    return SUCCEEDED(frame->Commit()) && SUCCEEDED(encoder->Commit());
}

/// Номер кадра с начала свопов в текущем запуске.
inline bool requested() {
    static unsigned frame{};
    static unsigned index=[]{
        char buffer[16]{};
        auto size=GetEnvironmentVariableA("RSE_SAMPLE",buffer,sizeof(buffer));
        return size && size<sizeof(buffer)?unsigned(std::atoi(buffer)):0u;
    }();
    return ++frame==index;
}
}
