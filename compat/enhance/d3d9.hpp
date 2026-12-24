/**
 * Постобработка нативного вывода D3D7 через D3D9Ex. Объекты GPU
 * кешируются до смены размера или устройства, игровой state block
 * восстанавливается до Present. В сборку виртуальной машины не входит.
 */
#pragma once
#include "settings.hpp"
#include "runtime.hpp"
#include "depth9.hpp"
#include "shader.hpp"
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <string>

namespace rse::enhance {
/// Ресурсы одного устройства. Вызывается после EndScene и до Present.
class Pass9 {
    template<class T> using Ref=Microsoft::WRL::ComPtr<T>;
    Ref<IDirect3DTexture9> image;
    Ref<IDirect3DPixelShader9> shader;
    UINT width{},height{};
    bool pyramid{},depthEnabled{};
    float lod{};
    Ref<IDirect3DTexture9> depthMap;
    bool init(IDirect3DDevice9* device,const D3DSURFACE_DESC& desc,Settings profile) {
        width=desc.Width;
        height=desc.Height;
        lod=environmentLod(width,height,profile.light,profile.surface,profile.glow,profile.atmosphere,profile.reconstruction);
        if(lod>0) {
            const auto result=device->CreateTexture(width,height,0,D3DUSAGE_RENDERTARGET|D3DUSAGE_AUTOGENMIPMAP,
                desc.Format,D3DPOOL_DEFAULT,&image,nullptr);
            pyramid=result==D3D_OK && SUCCEEDED(image->SetAutoGenFilterType(D3DTEXF_LINEAR));
            if(!pyramid)image.Reset();
        }
        if(!pyramid && FAILED(device->CreateTexture(width,height,1,D3DUSAGE_RENDERTARGET,desc.Format,
                                        D3DPOOL_DEFAULT,&image,nullptr))) return false;
        std::string code=R"(
#define vec2 float2
#define vec3 float3
#define vec4 float4
#define mix lerp
#define sampleAt(p) tex2D(frame,p)
sampler2D frame : register(s0);
sampler2D diffuseSampler : register(s1);
sampler2D sceneDepth : register(s2);
float4 options : register(c3);
#define RSE_PYRAMID
#define RSE_DEPTH9
#define RSE_DEPTH
#define haveDepth options.z
#define texture2D(s,p) tex2Dlod(s,float4(p,0,0))
#define inversesqrt rsqrt
#define pyramidAt(p,l) tex2Dlod(diffuseSampler,float4(p,0,l))
float4 scale : register(c0);
float4 finishFX : register(c2);
float4 amount : register(c1);
)";
        code+=kernel;
        code+=depthLightingEnabled()?"float4 main(float2 uv:TEXCOORD0):COLOR0 {return depthLighting(uv);}":"float4 main(float2 uv:TEXCOORD0):COLOR0 {return enhance(uv,scale.xy,amount.xyz,float3(amount.w,scale.zw),finishFX);}";
        Ref<ID3DBlob> bytecode,errors;
        // Старый полный проход на ps_3_0 при O3 превышает лимит временных регистров.
        auto hr=D3DCompile(code.data(),code.size(),nullptr,nullptr,nullptr,"main","ps_3_0",
                            depthLightingEnabled()?D3DCOMPILE_OPTIMIZATION_LEVEL3:D3DCOMPILE_OPTIMIZATION_LEVEL1,0,&bytecode,&errors);
        if(FAILED(hr)) {
#ifdef RSE_SHADER_DIAGNOSTICS
            if(errors)std::fputs(static_cast<const char*>(errors->GetBufferPointer()),stderr);
#endif
            if(errors) OutputDebugStringA(static_cast<const char*>(errors->GetBufferPointer()));
            return false;
        }
        return SUCCEEDED(device->CreatePixelShader(static_cast<DWORD*>(bytecode->GetBufferPointer()),&shader));
    }
    HRESULT draw(IDirect3DDevice9* d,Settings profile) {
        struct Vertex { float x,y,z,w,u,v; };
        float x=float(width)-.5f,y=float(height)-.5f;
        Vertex quad[]={{-.5f,-.5f,0,1,0,0},{x,-.5f,0,1,1,0},{-.5f,y,0,1,0,1},{x,y,0,1,1,1}};
        float params[]={1.f/width,1.f/height,profile.light,profile.split?1.f:0.f,profile.detail,profile.color,profile.edges,profile.recovery,profile.surface,profile.glow,profile.atmosphere,profile.geometry,0,pyramid?lod:0,depthEnabled?1.f:0.f,0};
        // Диагностический режим включается только для специального запуска теста.
        static const bool probe=GetEnvironmentVariableA("RSE_DEPTH_VIEW",nullptr,0)>0;
        if(probe && depthLightingEnabled() && GetFileAttributesW(L"rse-depth.request")!=INVALID_FILE_ATTRIBUTES)
            params[15]=1.f;
        D3DVIEWPORT9 viewport{0,0,width,height,0,1};
        for(auto key:{D3DRS_ZENABLE,D3DRS_ALPHATESTENABLE,D3DRS_ALPHABLENDENABLE,D3DRS_STENCILENABLE,
                      D3DRS_SCISSORTESTENABLE,D3DRS_FOGENABLE,D3DRS_SRGBWRITEENABLE,D3DRS_CLIPPLANEENABLE})
            d->SetRenderState(key,FALSE);
        d->SetRenderState(D3DRS_CULLMODE,D3DCULL_NONE);
        d->SetRenderState(D3DRS_FILLMODE,D3DFILL_SOLID);
        d->SetRenderState(D3DRS_COLORWRITEENABLE,15);
        d->SetSamplerState(0,D3DSAMP_SRGBTEXTURE,FALSE);
        d->SetSamplerState(0,D3DSAMP_MINFILTER,D3DTEXF_POINT);
        d->SetSamplerState(0,D3DSAMP_MAGFILTER,D3DTEXF_POINT);
        d->SetSamplerState(0,D3DSAMP_MIPFILTER,D3DTEXF_NONE);
        d->SetSamplerState(0,D3DSAMP_ADDRESSU,D3DTADDRESS_CLAMP);
        d->SetSamplerState(0,D3DSAMP_ADDRESSV,D3DTADDRESS_CLAMP);
        for(DWORD slot:{1u,2u}) {
            const auto filter=slot==1?D3DTEXF_LINEAR:D3DTEXF_POINT;
            d->SetSamplerState(slot,D3DSAMP_ADDRESSU,D3DTADDRESS_CLAMP);
            d->SetSamplerState(slot,D3DSAMP_ADDRESSV,D3DTADDRESS_CLAMP);
            d->SetSamplerState(slot,D3DSAMP_SRGBTEXTURE,FALSE);
            d->SetSamplerState(slot,D3DSAMP_MINFILTER,filter);
            d->SetSamplerState(slot,D3DSAMP_MAGFILTER,filter);
            d->SetSamplerState(slot,D3DSAMP_MAXMIPLEVEL,0);
            d->SetSamplerState(slot,D3DSAMP_MIPMAPLODBIAS,0);
            d->SetSamplerState(slot,D3DSAMP_MIPFILTER,slot==1?D3DTEXF_LINEAR:D3DTEXF_NONE);
        }
        if(FAILED(d->SetTexture(1,image.Get())) || FAILED(d->SetTexture(2,depthMap.Get())))return E_FAIL;
        if(FAILED(d->SetViewport(&viewport)) || FAILED(d->SetTexture(0,image.Get())) ||
           FAILED(d->SetVertexShader(nullptr)) || FAILED(d->SetFVF(D3DFVF_XYZRHW|D3DFVF_TEX1)) ||
           FAILED(d->SetPixelShader(shader.Get())) || FAILED(d->SetPixelShaderConstantF(0,params,4)))
            return E_FAIL;
        return d->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP,2,quad,sizeof(Vertex));
    }
public:
    /// Возвращает фактически включённые возможности прохода для диагностики.
    unsigned features() const {return (pyramid?1u:0u)|(depthEnabled?2u:0u);}
    /// Возвращает S_FALSE для выключенного профиля. При ошибке сохраняет исходный кадр.
    HRESULT process(IDirect3DDevice9* d,Settings profile) {
        if(!profile.active()) return S_FALSE;
        Ref<IDirect3DSurface9> back,target,copy;
        D3DSURFACE_DESC desc{};
        if(FAILED(d->GetBackBuffer(0,0,D3DBACKBUFFER_TYPE_MONO,&back)) ||
           FAILED(d->GetRenderTarget(0,&target)) || target.Get()!=back.Get() ||
           FAILED(back->GetDesc(&desc))) return D3DERR_INVALIDCALL;
        const float requested=environmentLod(desc.Width,desc.Height,profile.light,profile.surface,
                                              profile.glow,profile.atmosphere,profile.reconstruction);
        if(width!=desc.Width || height!=desc.Height || requested!=lod) {
            *this={};
            if(!init(d,desc,profile)) return E_FAIL;
        }
        Ref<IDirect3DStateBlock9> state;
        if(!shader || FAILED(image->GetSurfaceLevel(0,&copy)) ||
           FAILED(d->StretchRect(back.Get(),nullptr,copy.Get(),nullptr,D3DTEXF_NONE)) ||
           FAILED(d->CreateStateBlock(D3DSBT_ALL,&state)) || FAILED(d->BeginScene())) return E_FAIL;
        if(pyramid)image->GenerateMipSubLevels();
        Ref<IDirect3DSurface9> z;
        D3DSURFACE_DESC depthDesc{};
        depthEnabled=profile.geometry>0 && SUCCEEDED(d->GetDepthStencilSurface(&z)) &&
            SUCCEEDED(z->GetDesc(&depthDesc)) && depthDesc.Format==readableDepthFormat &&
            SUCCEEDED(z->GetContainer(IID_PPV_ARGS(&depthMap))) &&
            SUCCEEDED(d->SetDepthStencilSurface(nullptr));
        if(!depthEnabled)depthMap.Reset();
        auto hr=draw(d,profile);
        auto restore=state->Apply();
        if(depthEnabled) {
            auto rebound=d->SetDepthStencilSurface(z.Get());
            if(FAILED(rebound))restore=rebound;
        }
        depthMap.Reset();
        d->EndScene();
        return FAILED(restore)?restore:hr;
    }
};
}
