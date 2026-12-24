/**
 * Совместимый с ps_1_1 проход D3D8. Две симметричные билинейные выборки
 * оценивают локальную деталь. Коэффициент усиления уменьшается при резком
 * перепаде. Насыщенность вычисляется относительно яркости пикселя.
 */
#pragma once
#include "depth8.hpp"

namespace rse::enhance {
namespace legacy {
// Кодируем команды напрямую по токенам D3D8 SDK, без зависимости от D3DX.
constexpr DWORD dst(DWORD reg) { return 0x80000000u|D3DSP_WRITEMASK_ALL|reg; }
constexpr DWORD src(DWORD reg) { return 0x80e40000u|reg; }
constexpr DWORD tex=D3DSPR_TEXTURE, con=D3DSPR_CONST;
// ps_1_1: разность глубины приёмника и двух соседей убирает наклон плоскости.
constexpr DWORD timesFour=2u<<D3DSP_DSTSHIFT_SHIFT;
constexpr DWORD depthPixel[]={
    D3DPS_VERSION(1,1),
    D3DSIO_TEX,dst(tex), D3DSIO_TEX,dst(tex+1), D3DSIO_TEX,dst(tex+2), D3DSIO_TEX,dst(tex+3),
    D3DSIO_ADD,dst(1),src(tex+2),src(tex+3),
    D3DSIO_MAD,dst(1)|timesFour,src(1),src(con)|D3DSPSM_NEG,src(tex+1),
    D3DSIO_DP3,dst(1)|timesFour,src(1),src(con+1),
    D3DSIO_MUL,dst(1)|timesFour|D3DSPDM_SATURATE,src(1),src(con+2),
    D3DSIO_MUL,dst(1),src(1),src(con+3),
    D3DSIO_MAD,dst(0),src(tex),src(1)|D3DSPSM_NEG,src(tex),
    D3DSIO_END
};
constexpr DWORD viewPixel[]={
    D3DPS_VERSION(1,1),D3DSIO_TEX,dst(tex+1),
    D3DSIO_SUB,dst(1)|timesFour,src(con+2),src(tex+1),
    D3DSIO_DP3,dst(0)|timesFour,src(1),src(con+1),
    D3DSIO_END
};
constexpr DWORD pixel[]={
    D3DPS_VERSION(1,1),
    D3DSIO_TEX,dst(tex), D3DSIO_TEX,dst(tex+1), D3DSIO_TEX,dst(tex+2),
    D3DSIO_ADD,dst(1),src(tex+1),src(tex+2),
    D3DSIO_MAD,dst(1),src(1),src(con)|D3DSPSM_NEG,src(tex),
    D3DSIO_MUL,dst(0),src(1),src(1),
    D3DSIO_MAD,dst(0)|D3DSPDM_SATURATE,src(0),src(con+1)|D3DSPSM_NEG,src(con+2),
    D3DSIO_MAD,dst(0),src(0),src(1),src(tex),
    D3DSIO_DP3,dst(1),src(0),src(con+3),
    D3DSIO_SUB,dst(1),src(0),src(1),
    D3DSIO_MAD,dst(0),src(1),src(con+4),src(0),
    D3DSIO_END
};
}
/// Кеш привязан к реальному устройству. Освобождается перед Reset и Release.
class Pass8 {
    IDirect3DTexture8* image{};
    DWORD shader{},view{};
    bool attempted{};
    HRESULT draw(IDirect3DDevice8* d,const D3DSURFACE_DESC& desc,Settings profile,IDirect3DTexture8* depth=nullptr) {
        auto v=d->lpVtbl;
        D3DVIEWPORT8 vp{0,0,desc.Width,desc.Height,0,1};
        const float k=profile.detail, s=profile.color*.32f;
        const float params[]={.5f,.5f,.5f,.5f, 4,4,4,0, k,k,k,0, .299f,.587f,.114f,0, s,s,s,0};
        const float shade=profile.light*.85f;
        const float zParams[]={.5f,.5f,.5f,.5f, 1,0,0,0, 1,1,1,1, shade,shade,shade,0};
        const bool debug=view && GetFileAttributesW(L"rse-depth.request")!=INVALID_FILE_ATTRIBUTES;
        if(FAILED(v->SetViewport(d,&vp)) || FAILED(v->SetVertexShader(d,D3DFVF_XYZRHW|(depth?D3DFVF_TEX4:D3DFVF_TEX3)))
           || FAILED(v->SetPixelShader(d,debug?view:shader)) || FAILED(v->SetPixelShaderConstant(d,0,depth?zParams:params,depth?4:5))) return E_FAIL;
        for(auto key:{D3DRS_ZENABLE,D3DRS_ALPHATESTENABLE,D3DRS_ALPHABLENDENABLE,D3DRS_STENCILENABLE,
                      D3DRS_FOGENABLE,D3DRS_CLIPPLANEENABLE}) v->SetRenderState(d,key,FALSE);
        v->SetRenderState(d,D3DRS_CULLMODE,D3DCULL_NONE);
        v->SetRenderState(d,D3DRS_FILLMODE,D3DFILL_SOLID);
        v->SetRenderState(d,D3DRS_COLORWRITEENABLE,15);
        for(DWORD i=0;i<(depth?4u:3u);++i) {
            if(FAILED(v->SetTexture(d,i,reinterpret_cast<IDirect3DBaseTexture8*>(i && depth?depth:image)))) return E_FAIL;
            v->SetTextureStageState(d,i,D3DTSS_TEXCOORDINDEX,i);
            v->SetTextureStageState(d,i,D3DTSS_TEXTURETRANSFORMFLAGS,D3DTTFF_DISABLE);
            v->SetTextureStageState(d,i,D3DTSS_MINFILTER,D3DTEXF_LINEAR);
            v->SetTextureStageState(d,i,D3DTSS_MAGFILTER,D3DTEXF_LINEAR);
            v->SetTextureStageState(d,i,D3DTSS_MIPFILTER,D3DTEXF_NONE);
            v->SetTextureStageState(d,i,D3DTSS_ADDRESSU,D3DTADDRESS_CLAMP);
            v->SetTextureStageState(d,i,D3DTSS_ADDRESSV,D3DTADDRESS_CLAMP);
        }
        struct Vertex { float x,y,z,w,u,v,a,b,c,e,f,g; };
        Vertex quad[4]{};
        float du=.5f/desc.Width,dv=.5f/desc.Height;
        for(int i=0;i<4;++i) {
            float x=float(i%2),y=float(i/2);
            quad[i]={x*desc.Width-.5f,y*desc.Height-.5f,0,1,x,y,x-du,y-dv,x+du,y+dv,0,0};
            if(depth)quad[i]={x*desc.Width-.5f,y*desc.Height-.5f,0,1,x,y,x,y,x-12*du,y-8*dv,x+12*du,y+8*dv};
        }
        return v->DrawPrimitiveUP(d,D3DPT_TRIANGLESTRIP,2,quad,sizeof(Vertex));
    }
public:
    /// Удаляет ресурсы до уничтожения или сброса устройства.
    void clear(IDirect3DDevice8* d) {
        if(image) image->lpVtbl->Release(image);
        if(view)d->lpVtbl->DeletePixelShader(d,view);
        if(shader) d->lpVtbl->DeletePixelShader(d,shader);
        *this={};
    }
    /// Обрабатывает только основной буфер, оставляя неподдерживаемые форматы без изменений.
    HRESULT process(IDirect3DDevice8* d,Settings profile,IDirect3DTexture8* depth=nullptr) {
        if(!depth && !profile.detail && !profile.color) return S_FALSE;
        auto v=d->lpVtbl;
        IDirect3DSurface8 *back{},*target{},*copy{};
        D3DSURFACE_DESC desc{};
        HRESULT hr=v->GetBackBuffer(d,0,D3DBACKBUFFER_TYPE_MONO,&back);
        if(SUCCEEDED(hr)) hr=v->GetRenderTarget(d,&target);
        if(SUCCEEDED(hr)) hr=target==back?back->lpVtbl->GetDesc(back,&desc):E_FAIL;
        if(SUCCEEDED(hr) && !attempted) {
            attempted=true;
            hr=v->CreatePixelShader(d,depth?legacy::depthPixel:legacy::pixel,&shader);
            if(depth && GetEnvironmentVariableW(L"RSE_DEPTH_VIEW",nullptr,0))
                v->CreatePixelShader(d,legacy::viewPixel,&view);
            if(SUCCEEDED(hr)) hr=v->CreateTexture(d,desc.Width,desc.Height,1,D3DUSAGE_RENDERTARGET,
                                                   desc.Format,D3DPOOL_DEFAULT,&image);
        }
        if(SUCCEEDED(hr)) hr=image?image->lpVtbl->GetSurfaceLevel(image,0,&copy):E_FAIL;
        if(SUCCEEDED(hr)) hr=v->CopyRects(d,back,nullptr,0,copy,nullptr);
        if(copy) copy->lpVtbl->Release(copy);
        if(target) target->lpVtbl->Release(target);
        if(back) back->lpVtbl->Release(back);
        DWORD block{};
        if(SUCCEEDED(hr)) hr=v->CreateStateBlock(d,D3DSBT_ALL,&block);
        if(FAILED(hr)) return hr;
        hr=v->BeginScene(d);
        if(SUCCEEDED(hr)) {
            hr=draw(d,desc,profile,depth);
            auto restore=v->ApplyStateBlock(d,block);
            v->EndScene(d);
            if(FAILED(restore)) hr=restore;
        }
        v->DeleteStateBlock(d,block);
        return hr;
    }
};
}
