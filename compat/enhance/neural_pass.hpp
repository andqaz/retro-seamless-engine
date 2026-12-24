/**
 * Промежуточные текстуры анализа RSE. Повторно использует полноэкранный
 * треугольник и пирамиду D3D11 Output. Не читает кадры на CPU.
 */
#pragma once
#include <d3d11.h>
#include <winrt/base.h>
#include <array>

namespace rse::enhance {
/// Выполняет один проход для каждых 4×4 пикселей исходного окна.
class NeuralPass {
    winrt::com_ptr<ID3D11PixelShader> shader;
    std::array<winrt::com_ptr<ID3D11RenderTargetView>,6> targets;
    std::array<winrt::com_ptr<ID3D11ShaderResourceView>,6> maps;
    D3D11_VIEWPORT viewport{};
public:
    static constexpr char code[]=
#include "neural_analysis.inc"
    ;

    /// При ошибке драйвера бросает hresult_error, вызывающая сторона оставляет обычный фильтр.
    void setup(ID3D11Device* device,UINT width,UINT height,ID3DBlob* bytecode) {
        using winrt::check_hresult;
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width=(width+3)/4;
        desc.Height=(height+3)/4;
        desc.MipLevels=desc.ArraySize=desc.SampleDesc.Count=1;
        desc.BindFlags=D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_RENDER_TARGET;
        viewport={0,0,float(desc.Width),float(desc.Height),0,1};
        for(size_t i=0;i<maps.size();++i) {
            desc.Format=i==1?DXGI_FORMAT_R16G16B16A16_FLOAT:DXGI_FORMAT_R8G8B8A8_UNORM;
            winrt::com_ptr<ID3D11Texture2D> tex;
            check_hresult(device->CreateTexture2D(&desc,nullptr,tex.put()));
            check_hresult(device->CreateRenderTargetView(tex.get(),nullptr,targets[i].put()));
            check_hresult(device->CreateShaderResourceView(tex.get(),nullptr,maps[i].put()));
        }
        check_hresult(device->CreatePixelShader(bytecode->GetBufferPointer(),bytecode->GetBufferSize(),nullptr,shader.put()));
    }

    /// Сохраняет анализ в t2–t4 и t8–t10. Владелец восстанавливает viewport и снимает привязки.
    void analyze(ID3D11DeviceContext* context) const {
        ID3D11RenderTargetView* outputs[]={targets[0].get(),targets[1].get(),targets[2].get(),targets[3].get(),targets[4].get(),targets[5].get()};
        context->OMSetRenderTargets(6,outputs,nullptr);
        context->RSSetViewports(1,&viewport);
        context->PSSetShader(shader.get(),nullptr,0);
        context->Draw(3,0);
        context->OMSetRenderTargets(0,nullptr,nullptr);
        ID3D11ShaderResourceView* inputs[]={maps[0].get(),maps[1].get(),maps[2].get()};
        context->PSSetShaderResources(2,3,inputs);
        ID3D11ShaderResourceView* lighting[]={maps[3].get(),maps[4].get(),maps[5].get()};
        context->PSSetShaderResources(8,3,lighting);
    }
};
}
