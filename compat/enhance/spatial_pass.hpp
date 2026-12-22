/**
 * Пространственная реконструкция для захвата D3D11.
 * Три свёртки используют две пары переиспользуемых карт без чтения на CPU.
 * Output передаёт компилятор и снимает привязку результата t5 после вывода.
 */
#pragma once
#include <array>
#include <string>
#include <d3d11.h>
#include <winrt/base.h>

namespace rse::enhance {
/// Ресурсы сети на время жизни одного окна захвата.
class SpatialPass {
    template<class T> using Ptr=winrt::com_ptr<T>;
    std::array<Ptr<ID3D11PixelShader>,3> shaders;
    std::array<Ptr<ID3D11RenderTargetView>,4> targets;
    std::array<Ptr<ID3D11ShaderResourceView>,4> maps;
    Ptr<ID3D11Buffer> model;
    D3D11_VIEWPORT viewport{};
    static constexpr char kernelCode[]=
#include "spatial_kernel.inc"
    ;
    static constexpr float weights[]={
#include "spatial_weights.inc"
    };
    static_assert(sizeof(weights)==293*16);
public:
    /// Выделяет карты признаков для входа w×h. Ошибки DX обрабатывает Output.
    template<class Compiler>
    void setup(ID3D11Device* device,UINT w,UINT h,Compiler compile) {
        using winrt::check_hresult;
        static const auto programs=[compile] {
            std::array<Ptr<ID3DBlob>,3> blobs;
            for(size_t i=0;i<blobs.size();++i)
                blobs[i]=compile("#define STAGE "+std::to_string(i)+"\n"+kernelCode,"ps_4_0");
            return blobs;
        }();
        for(size_t i=0;i<programs.size();++i)
            check_hresult(device->CreatePixelShader(programs[i]->GetBufferPointer(),
                programs[i]->GetBufferSize(),nullptr,shaders[i].put()));
        D3D11_BUFFER_DESC buffer{sizeof(weights),D3D11_USAGE_IMMUTABLE,D3D11_BIND_CONSTANT_BUFFER};
        D3D11_SUBRESOURCE_DATA data{weights};
        check_hresult(device->CreateBuffer(&buffer,&data,model.put()));
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width=(w+1)/2;
        desc.Height=(h+1)/2;
        desc.ArraySize=desc.MipLevels=desc.SampleDesc.Count=1;
        desc.Format=DXGI_FORMAT_R16G16B16A16_FLOAT;
        desc.BindFlags=D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_RENDER_TARGET;
        viewport={0,0,float(desc.Width),float(desc.Height),0,1};
        for(size_t i=0;i<maps.size();++i) {
            Ptr<ID3D11Texture2D> tex;
            check_hresult(device->CreateTexture2D(&desc,nullptr,tex.put()));
            check_hresult(device->CreateRenderTargetView(tex.get(),nullptr,targets[i].put()));
            check_hresult(device->CreateShaderResourceView(tex.get(),nullptr,maps[i].put()));
        }
    }

    /// Читает исходный t0 и оставляет поправки четырёх фаз в t5.
    void render(ID3D11DeviceContext* ctx) const {
        auto buffer=model.get();
        ctx->PSSetConstantBuffers(1,1,&buffer);
        ctx->RSSetViewports(1,&viewport);
        ID3D11ShaderResourceView* empty[2]{};
        for(size_t i=0;i<shaders.size();++i) {
            size_t dst=(i%2)*2;
            ID3D11RenderTargetView* out[]={targets[dst].get(),targets[dst+1].get()};
            ctx->OMSetRenderTargets(i==2?1:2,out,nullptr);
            if(i) {
                ID3D11ShaderResourceView* in[]={maps[2-dst].get(),maps[3-dst].get()};
                ctx->PSSetShaderResources(6,2,in);
            }
            ctx->PSSetShader(shaders[i].get(),nullptr,0);
            ctx->Draw(3,0);
            ctx->PSSetShaderResources(6,2,empty);
        }
        ctx->OMSetRenderTargets(0,nullptr,nullptr);
        auto output=maps[0].get();
        ctx->PSSetShaderResources(5,1,&output);
        buffer=nullptr;
        ctx->PSSetConstantBuffers(1,1,&buffer);
    }
};
}
