/**
 * Контроль реконструкции Direct3D 8 на аппаратном устройстве теста enhance.
 * Проверяет декодирование альфы, восстановление mip-уровней, обратную
 * привязку, повторное использование кеша и освобождение ресурсов.
 */
#pragma once
#include "../enhance/material8.hpp"

/// Возвращает false при неверной альфе или нарушении жизненного цикла текстур.
inline bool verifyMaterials8(IDirect3DDevice8* device){
    // Проверяем перенос детали через два масштаба и защиту вырезов.
    rse::pixel::Pixels fine(16*16,0xff606060),coarse(8*8,0xff606060);
    for(unsigned row:{8u,9u})for(unsigned col:{8u,9u})fine[row*16+col]=0xff686868;
    coarse[35]=0x00606060;
    rse::pixel::resolveMip(coarse,fine,8,8);
    if(coarse[36]<=0xff606060 || coarse[35]!=0x00606060 || coarse[18]!=0xff606060)return false;
    // Проверяем длину нормалей, знак склона, границы ORM и неизменность альфы.
    auto map=rse::maps::derive(fine,16,16);
    if(map.size()!=fine.size() || map[8*16+7].nx>=0 || map[8*16+10].nx<=0)return false;
    for(const auto& m:map){
        if(std::abs(m.nx*m.nx+m.ny*m.ny+m.nz*m.nz-1.f)>.0001f ||
           m.roughness<0 || m.roughness>1 || m.ao<0 || m.ao>1 || m.metal<0 || m.metal>1)return false;
    }
    fine[8*16+7]=0x40505050;
    rse::maps::bake(fine,16,16);
    if(fine[8*16+7]!=0x40505050 || fine[51]!=0xff606060)return false;
    using Base=IDirect3DBaseTexture8;
    unsigned char block[16]={255,0,0,0,0,0,0,0,0,248};
    unsigned rgba[16]{};
    rse::pixel::decodeBlock(block,5,rgba,4,4,4);
    if(rgba[0]!=0xffff0000)return false;
    rse::pixel::decodeBlock(block,2,rgba,4,4,4);
    if(rgba[0]!=0xffff0000 || rgba[2]!=0x00ff0000)return false;
    IDirect3DTexture8* t{};
    if(FAILED(device->lpVtbl->CreateTexture(device,64,64,0,0,D3DFMT_A8R8G8B8,D3DPOOL_MANAGED,&t)))return false;
    rse::material::Cache8 cache;
    auto test=[&](){
        for(UINT n=64,l=0;n;n>>=1,++l){
            D3DLOCKED_RECT lock{};
            if(FAILED(t->lpVtbl->LockRect(t,l,&lock,nullptr,0)))return false;
            for(UINT y=0;y<n;++y)for(UINT x=0;x<n;++x)
                reinterpret_cast<unsigned*>(static_cast<BYTE*>(lock.pBits)+lock.Pitch*y)[x]=0xff303030+0x10101*x;
            if(FAILED(t->lpVtbl->UnlockRect(t,l)))return false;
        }
        auto original=reinterpret_cast<Base*>(t);
        if(cache.select(original)!=original)return false;
        auto result=original;
        for(int i=0;i<1000 && result==original;++i){
            Sleep(2);
            cache.poll(device);
            result=cache.select(original);
        }
        if(result==original || cache.select(original)!=result)return false;
        auto image=reinterpret_cast<IDirect3DTexture8*>(result);
        D3DSURFACE_DESC desc{};
        if(FAILED(image->lpVtbl->GetLevelDesc(image,0,&desc)) || desc.Width!=256)return false;
        D3DLOCKED_RECT lock{};
        if(FAILED(image->lpVtbl->LockRect(image,2,&lock,nullptr,D3DLOCK_READONLY)))return false;
        bool same=static_cast<unsigned*>(lock.pBits)[3]==0xff333333;
        image->lpVtbl->UnlockRect(image,2);
        result->lpVtbl->AddRef(result);
        cache.original(result);
        result->lpVtbl->Release(result);
        return same && result==original;
    };
    bool ok=test();
    cache.clear();
    t->lpVtbl->Release(t);
    printf("D3D8 texture cache %s\n",ok?"passed":"failed");
    return ok;
}
