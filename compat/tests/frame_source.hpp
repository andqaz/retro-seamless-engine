/**
 * Загрузка архивного кадра через WIC для проверок галереи и времени GPU.
 * Файлы читаются только при подготовке, масштабирование выполняется до замеров.
 */
#pragma once
#include <d3d11.h>
#include <winrt/base.h>
#include <wincodec.h>
#include <filesystem>
#include <vector>

namespace rse::test {
/// Возвращает BGRA-текстуру и её размеры. Ошибки WIC и D3D передаются вызывающему коду.
inline winrt::com_ptr<ID3D11Texture2D> frameSource(ID3D11Device* device,const std::filesystem::path& input,
        UINT& w,UINT& h,UINT width=0,UINT height=0) {
    using namespace winrt;
    auto factory=create_instance<IWICImagingFactory>(CLSID_WICImagingFactory);
    com_ptr<IWICBitmapDecoder> decoder;
    check_hresult(factory->CreateDecoderFromFilename(input.c_str(),nullptr,GENERIC_READ,
        WICDecodeMetadataCacheOnLoad,decoder.put()));
    com_ptr<IWICBitmapFrameDecode> frame;
    check_hresult(decoder->GetFrame(0,frame.put()));
    com_ptr<IWICFormatConverter> converter;
    check_hresult(factory->CreateFormatConverter(converter.put()));
    check_hresult(converter->Initialize(frame.get(),GUID_WICPixelFormat32bppBGRA,WICBitmapDitherTypeNone,
        nullptr,0,WICBitmapPaletteTypeCustom));

    check_hresult(converter->GetSize(&w,&h));
    if(!w || !h || w>8192 || h>8192) throw hresult_invalid_argument();
    com_ptr<IWICBitmapScaler> scaler;
    if(width && height && (w!=width || h!=height)) {
        check_hresult(factory->CreateBitmapScaler(scaler.put()));
        check_hresult(scaler->Initialize(converter.get(),width,height,WICBitmapInterpolationModeLinear));
        w=width;
        h=height;
    }
    auto source=scaler?static_cast<IWICBitmapSource*>(scaler.get()):converter.get();
    std::vector<BYTE> pixels(w*h*4);
    check_hresult(source->CopyPixels(nullptr,w*4,UINT(pixels.size()),pixels.data()));
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width=w;
    desc.Height=h;
    desc.ArraySize=desc.MipLevels=desc.SampleDesc.Count=1;
    desc.Format=DXGI_FORMAT_B8G8R8A8_UNORM;
    D3D11_SUBRESOURCE_DATA data{pixels.data(),w*4,0};
    com_ptr<ID3D11Texture2D> texture;
    check_hresult(device->CreateTexture2D(&desc,&data,texture.put()));
    return texture;
}
}
