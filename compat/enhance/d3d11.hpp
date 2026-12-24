/**
 * Обработка клиентской области захваченного окна на GPU.
 * Копирует только игровой прямоугольник, применяет общее ядро RSE и выводит
 * результат в отдельное окно без переноса пикселей в память процессора.
 */
#pragma once
#include <d3d11.h>
#include <dxgi1_2.h>
#include <d3dcompiler.h>
#include <winrt/base.h>
#include <string>
#include <functional>
#include <algorithm>
#include <cmath>
#include "shader.hpp"
#include "runtime.hpp"
#include "history_budget.hpp"
#include "neural_pass.hpp"
#include "spatial_pass.hpp"
#pragma comment(lib,"d3d11.lib")
#pragma comment(lib,"d3dcompiler.lib")

namespace rse::enhance {
/// Ресурсы одного окна фиксированного размера. Ошибки DX передаются как hresult_error.
class Output {
    template<class T> using Ptr=winrt::com_ptr<T>;
    Ptr<ID3D11DeviceContext> context;
    Ptr<IDXGISwapChain1> chain;
    Ptr<ID3D11RenderTargetView> target;
    Ptr<ID3D11Texture2D> source;
    Ptr<ID3D11ShaderResourceView> view;
    Ptr<ID3D11Texture2D> history;
    Ptr<ID3D11ShaderResourceView> historyView;
    ULONGLONG lastFrame{};
    HistoryBudget budget;
    Ptr<ID3D11Buffer> spatial,basic;
    NeuralPass neural;
    SpatialPass decoder;
    bool ready{},active{};
    bool usedHistory{};
    Ptr<ID3D11SamplerState> sampler,diffuseSampler;
    bool pyramid{};
    Ptr<ID3D11Buffer> params;
    Ptr<ID3D11VertexShader> vs;
    Ptr<ID3D11PixelShader> ps,emissionShader,spreadShader;
    Ptr<ID3D11RenderTargetView> emissionTarget,spreadTarget;
    Ptr<ID3D11ShaderResourceView> emissionView,spreadView;
    D3D11_VIEWPORT emissionViewport{};
    D3D11_VIEWPORT viewport{};
    bool keepLighting{};

    static Ptr<ID3DBlob> compile(const std::string& code,const char* model) {
        Ptr<ID3DBlob> blob,error;
        auto hr=D3DCompile(code.data(),code.size(),nullptr,nullptr,nullptr,"main",model,
            D3DCOMPILE_OPTIMIZATION_LEVEL3,0,blob.put(),error.put());
        if(error) OutputDebugStringA(static_cast<char*>(error->GetBufferPointer()));
        winrt::check_hresult(hr);
        return blob;
    }
public:
    /// Создаёт SDR-вывод размера w × h. Значения фильтра нормированы к 0..1.
    Output(ID3D11Device* device,HWND window,UINT w,UINT h,float detail,float color,
           float edges,float recovery,float light,bool split,float surface=0,float glow=0,float atmosphere=0,float geometry=0,int reconstruction=0,bool screenLight=false,unsigned char localLights=0) {
        using winrt::check_hresult;
        device->GetImmediateContext(context.put());
        Ptr<IDXGIAdapter> adapter;
        Ptr<IDXGIFactory2> factory;
        Ptr<IDXGIDevice> dx;
        check_hresult(device->QueryInterface(dx.put()));
        check_hresult(dx->GetAdapter(adapter.put()));
        check_hresult(adapter->GetParent(IID_PPV_ARGS(factory.put())));
        DXGI_SWAP_CHAIN_DESC1 desc{};
        desc.Width=w;
        desc.Height=h;
        desc.Format=DXGI_FORMAT_B8G8R8A8_UNORM;
        desc.SampleDesc.Count=1;
        desc.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;
        desc.BufferCount=2;
        desc.SwapEffect=DXGI_SWAP_EFFECT_DISCARD;
        check_hresult(factory->CreateSwapChainForHwnd(device,window,&desc,nullptr,nullptr,chain.put()));
        check_hresult(factory->MakeWindowAssociation(window,DXGI_MWA_NO_ALT_ENTER));
        Ptr<ID3D11Texture2D> back;
        check_hresult(chain->GetBuffer(0,IID_PPV_ARGS(back.put())));
        check_hresult(device->CreateRenderTargetView(back.get(),nullptr,target.put()));
        D3D11_TEXTURE2D_DESC texture{};
        back->GetDesc(&texture);
        texture.BindFlags=D3D11_BIND_SHADER_RESOURCE;
        texture.MiscFlags=0;
        UINT support{};
        if(localLights)reconstruction=0;
        const float lod=localLights?(light>0 && glow>0 ? 3.f:0.f):environmentLod(w,h,light,surface,glow,atmosphere,reconstruction);
        if(lod>0 &&
           SUCCEEDED(device->CheckFormatSupport(texture.Format,&support)) &&
           (support&D3D11_FORMAT_SUPPORT_MIP_AUTOGEN)) {
            auto levels=texture;
            levels.MipLevels=8;
            levels.BindFlags|=D3D11_BIND_RENDER_TARGET;
            levels.MiscFlags=D3D11_RESOURCE_MISC_GENERATE_MIPS;
            if(SUCCEEDED(device->CreateTexture2D(&levels,nullptr,source.put()))) {
                texture=levels;
                pyramid=true;
            }
        }
        if(localLights && pyramid){
            // Полный размер нужен лишь для композиции. Повторно используем буфер между кадрами.
            auto emissionDesc=texture;
            emissionDesc.Width=(w+3)/4;
            emissionDesc.Height=(h+3)/4;
            emissionDesc.MipLevels=1;
            emissionDesc.MiscFlags=0;
            emissionDesc.Format=DXGI_FORMAT_R16G16B16A16_FLOAT;
            Ptr<ID3D11Texture2D> spread;
            check_hresult(device->CreateTexture2D(&emissionDesc,nullptr,spread.put()));
            check_hresult(device->CreateRenderTargetView(spread.get(),nullptr,spreadTarget.put()));
            check_hresult(device->CreateShaderResourceView(spread.get(),nullptr,spreadView.put()));
            static const auto distribution=compile(
#include "strategy_spread.inc"
                ,"ps_4_0");
            check_hresult(device->CreatePixelShader(distribution->GetBufferPointer(),distribution->GetBufferSize(),nullptr,spreadShader.put()));
            // Усредняем мощность источников до рассеивания, чтобы не создавать лучи-спицы.
            emissionDesc.MipLevels=5;
            emissionDesc.MiscFlags=D3D11_RESOURCE_MISC_GENERATE_MIPS;
            Ptr<ID3D11Texture2D> radiance;
            check_hresult(device->CreateTexture2D(&emissionDesc,nullptr,radiance.put()));
            check_hresult(device->CreateRenderTargetView(radiance.get(),nullptr,emissionTarget.put()));
            check_hresult(device->CreateShaderResourceView(radiance.get(),nullptr,emissionView.put()));
            static const auto code=compile(
#include "strategy_emission.inc"
                ,"ps_4_0");
            check_hresult(device->CreatePixelShader(code->GetBufferPointer(),code->GetBufferSize(),nullptr,emissionShader.put()));
            emissionViewport={0,0,float(emissionDesc.Width),float(emissionDesc.Height),0,1};
        }
        if(!pyramid)check_hresult(device->CreateTexture2D(&texture,nullptr,source.put()));
        check_hresult(device->CreateShaderResourceView(source.get(),nullptr,view.put()));
        if(reconstruction==2) {
            if(FAILED(device->CreateTexture2D(&texture,nullptr,history.put())) ||
               FAILED(device->CreateShaderResourceView(history.get(),nullptr,historyView.put()))) {
                history=nullptr;
                reconstruction=1;
            }
        }
        D3D11_SAMPLER_DESC state{};
        state.AddressU=state.AddressV=state.AddressW=D3D11_TEXTURE_ADDRESS_CLAMP;
        state.Filter=D3D11_FILTER_MIN_MAG_MIP_POINT;
        state.MaxAnisotropy=1;
        state.ComparisonFunc=D3D11_COMPARISON_NEVER;
        check_hresult(device->CreateSamplerState(&state,sampler.put()));
        if(pyramid) {
            state.Filter=D3D11_FILTER_MIN_MAG_MIP_LINEAR;
            state.MaxLOD=7.f;
            check_hresult(device->CreateSamplerState(&state,diffuseSampler.put()));
        }
        if(pyramid && (reconstruction==1 || reconstruction==2)) {
            try {
                static const auto program=compile(NeuralPass::code,"ps_4_0");
                neural.setup(device,w,h,program.get());
                decoder.setup(device,w,h,compile);
                ready=true;
            } catch(const winrt::hresult_error&) {
                OutputDebugStringW(L"RSE Neural unavailable, using spatial filter\n");
            }
        }
        keepLighting=screenLight && ready;
        float data[]={1.f/w,1.f/h,light,split?1.f:0.f,detail,color,edges,recovery,surface,glow,atmosphere,geometry,float(reconstruction),pyramid?lod:0.f,ready?1.f:0.f,localLights?1.f+localLights:screenLight?1.f:0.f};
        D3D11_BUFFER_DESC buffer{sizeof(data),D3D11_USAGE_IMMUTABLE,D3D11_BIND_CONSTANT_BUFFER};
        D3D11_SUBRESOURCE_DATA init{data};
        check_hresult(device->CreateBuffer(&buffer,&init,params.put()));
        if(history || ready) {
            budget.setup(device,w,h);
            data[12]=1.f;
            check_hresult(device->CreateBuffer(&buffer,&init,spatial.put()));
            data[14]=0.f;
            check_hresult(device->CreateBuffer(&buffer,&init,basic.put()));
        }
        // Байткод одинаков для всех размеров и профилей. После смены фокуса
        // создаём только объекты нового устройства, без повторной компиляции.
        static const auto vertex=compile("float4 main(uint i:SV_VertexID):SV_Position{return float4(i==1?3:-1,i==2?-3:1,0,1);}","vs_4_0");
        static const auto pixel=compile(std::string(R"(
Texture2D image : register(t0);
Texture2D previousImage : register(t1);
SamplerState nearest : register(s0);
SamplerState diffuseSampler : register(s1);
#define RSE_CAPTURE
#define RSE_PYRAMID
#define inversesqrt rsqrt
#define pyramidAt(p,l) image.SampleLevel(diffuseSampler,p,l)
#define RSE_RECONSTRUCTION
#define reconstruction int(options.x)
#define historyAt(p) previousImage.SampleLevel(nearest,p,0)
cbuffer Settings { float4 scale; float4 amount; float4 finishing; float4 options; }
#define vec2 float2
#define vec3 float3
#define vec4 float4
#define mix lerp
#define sampleAt(p) image.SampleLevel(nearest,p,0)
)")+kernel+
#include "strategy_light.inc"
R"(
float4 main(float4 pos:SV_Position):SV_Target {
    if(options.w>1.5)return strategyLight(pos.xy*scale.xy);
    return enhance(pos.xy*scale.xy,scale.xy,amount.xyz,float3(amount.w,scale.zw),finishing);
})","ps_4_0");
        check_hresult(device->CreateVertexShader(vertex->GetBufferPointer(),vertex->GetBufferSize(),nullptr,vs.put()));
        check_hresult(device->CreatePixelShader(pixel->GetBufferPointer(),pixel->GetBufferSize(),nullptr,ps.put()));
        viewport={0,0,float(w),float(h),0,1};
    }
    /// Копирует область исходной текстуры и рисует в буфер без ожидания Present.
    /// Размер области должен совпадать с размерами вывода.
    void render(ID3D11Texture2D* frame,const D3D11_BOX& box) {
        const auto now=GetTickCount64();
        const bool allowed=(ready || history) && budget.start(context.get());
        // При перегрузке можно отказаться от истории, но нельзя переключать
        // освещение сцены между нейросетью и базовым фильтром каждые 16 кадров.
        active=ready && (keepLighting || allowed);
        usedHistory=history && allowed && lastFrame && now-lastFrame<=100;
        if(history) {
            std::swap(source,history);
            std::swap(view,historyView);
            lastFrame=now;
        }
        context->CopySubresourceRegion(source.get(),0,0,0,0,frame,0,&box);
        if(pyramid)context->GenerateMips(view.get());
        auto rt=target.get();
        ID3D11ShaderResourceView* tex[]={view.get(),usedHistory?historyView.get():view.get()};
        ID3D11SamplerState* filters[]={sampler.get(),diffuseSampler.get()};
        auto settings=basic && !allowed && !keepLighting?basic.get():history && !usedHistory?spatial.get():params.get();
        context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        context->VSSetShader(vs.get(),nullptr,0);
        context->PSSetShaderResources(0,2,tex);
        context->PSSetSamplers(0,2,filters);
        context->PSSetConstantBuffers(0,1,&settings);
        if(active) {
            neural.analyze(context.get());
            decoder.render(context.get());
        }
        if(emissionShader){
            auto targetLight=emissionTarget.get();
            context->OMSetRenderTargets(1,&targetLight,nullptr);
            context->RSSetViewports(1,&emissionViewport);
            context->PSSetShader(emissionShader.get(),nullptr,0);
            context->Draw(3,0);
            auto lighting=spreadTarget.get();
            context->OMSetRenderTargets(1,&lighting,nullptr);
            context->GenerateMips(emissionView.get());
            auto sources=emissionView.get();
            context->PSSetShaderResources(11,1,&sources);
            context->PSSetShader(spreadShader.get(),nullptr,0);
            context->Draw(3,0);
        }
        context->OMSetRenderTargets(1,&rt,nullptr);
        if(emissionView){
            auto lightMap=spreadView.get();
            context->PSSetShaderResources(11,1,&lightMap);
        }
        context->RSSetViewports(1,&viewport);
        context->PSSetShader(ps.get(),nullptr,0);
        context->Draw(3,0);
        if(history || ready)budget.finish(context.get());
        ID3D11ShaderResourceView* empty[12]{};
        context->PSSetShaderResources(0,12,empty);
    }
    /// Возвращает фактическое состояние сети после последнего кадра.
    bool usedNeural() const {return active;}
    /// Показывает, удалось ли выделить второй цветовой буфер.
    bool hasHistory() const { return bool(history); }
    /// Возвращает режим, фактически использованный последним проходом.
    bool usedTemporal() const { return usedHistory; }
    /// Обрабатывает проверенную область кадра. Возвращает true при успешном Present.
    bool draw(ID3D11Texture2D* frame,const D3D11_BOX& box,
              const std::function<void(ID3D11DeviceContext*,ID3D11Texture2D*,ID3D11Texture2D*)>& snapshot={}) {
        render(frame,box);
        if(snapshot) {
            Ptr<ID3D11Texture2D> back;
            winrt::check_hresult(chain->GetBuffer(0,IID_PPV_ARGS(back.put())));
            snapshot(context.get(),source.get(),back.get());
        }
        auto hr=chain->Present(0,0);
        winrt::check_hresult(hr);
        return hr==S_OK;
    }
};
}
