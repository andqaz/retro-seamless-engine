/**
 * Кеш статических текстур Direct3D 8. Вызовы устройства остаются в потоке
 * игры, расчёт двух новых верхних mip выполняется по одной копии в фоне.
 * При Reset и Release адаптер освобождает все принадлежащие ему ссылки.
 */
#pragma once
#include "material_cpu.hpp"
#include "settings.hpp"
#include "texture_scale4.hpp"
#include "texture_material.hpp"
#include <memory>
#include <atomic>
#include "material_bc.hpp"
namespace rse::material {
/// Хранит до 64 пар исходная карта / ресурс D3DPOOL_MANAGED для одного устройства.
class Cache8 {
    using Texture=IDirect3DTexture8;
    using Base=IDirect3DBaseTexture8;
    struct Entry { Texture* src{}; Texture* dst{}; };
    std::array<Entry,64> entries{};
    unsigned count{},pending{},width{},height{};
    struct Work {
        std::vector<pixel::Pixels> chain;
        unsigned w{},h{};
        HMODULE module{};
        std::atomic<bool> ready{};
    };
    std::shared_ptr<Work> task;
    // Держим модуль до возврата из callback, даже если игра уже отпустила
    // устройство. Ожидание потока в DllMain способно заблокировать выход.
    static void CALLBACK compute(PTP_CALLBACK_INSTANCE instance,void* context){
        std::unique_ptr<std::shared_ptr<Work>> owner(static_cast<std::shared_ptr<Work>*>(context));
        auto& job=**owner;
        FreeLibraryWhenCallbackReturns(instance,job.module);
        try{
            auto& chain=job.chain;
            if(!enhance::upscaleEnabled()){
                chain.erase(chain.begin(),chain.begin()+2);
            }else{
                maps::terrain(chain[2],job.w,job.h);
                chain[1]=pixel::expand(chain[2],job.w,job.h);
                chain[0]=scale4::expand(chain[2],job.w,job.h,true,false,enhance::surfaceCNN(),enhance::texturesOnly);
                unsigned w=job.w,h=job.h;
                for(size_t l=2;l<chain.size() && w>=8 && h>=8;++l){
                    pixel::resolveMip(chain[l],chain[l-1],w,h);
                    w/=2; h/=2;
                }
            }
            const unsigned factor=enhance::upscaleEnabled()?4:1;
            unsigned w=factor*job.w,h=factor*job.h;
            for(auto& level:chain){
                if(w<8 || h<8)break;
                maps::bake(level,w,h);
                w/=2; h/=2;
            }
        }
        catch(const std::exception&){job.chain.clear();}
        job.ready.store(true);
    }
    void enqueue(Texture* src){
        auto job=std::make_shared<Work>();
        const UINT levels=src->lpVtbl->GetLevelCount(src);
        job->chain.resize(levels+2);
        job->chain[2]=input;
        UINT w=width,h=height;
        for(UINT l=1;l<levels;++l){
            w=(std::max)(1u,w/2); h=(std::max)(1u,h/2);
            if(!read(src,l,w,h,job->chain[l+2]))return;
        }
        job->w=width; job->h=height;
        auto owner=std::make_unique<std::shared_ptr<Work>>(job);
        if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,reinterpret_cast<LPCWSTR>(&compute),&job->module))return;
        if(!TrySubmitThreadpoolCallback(compute,owner.get(),nullptr)){
            FreeLibrary(job->module);
            return;
        }
        owner.release();
        task=std::move(job);
    }
    pixel::Pixels input;
    static bool read(Texture* t,UINT level,UINT w,UINT h,pixel::Pixels& pixels){
        D3DSURFACE_DESC desc{};
        if(FAILED(t->lpVtbl->GetLevelDesc(t,level,&desc)) || w!=desc.Width || h!=desc.Height)return false;
        pixels.resize(w*h);
        D3DLOCKED_RECT lock{};
        if(FAILED(t->lpVtbl->LockRect(t,level,&lock,nullptr,D3DLOCK_READONLY)))return false;
        if(desc.Format>=D3DFMT_DXT1 && desc.Format<=D3DFMT_DXT5){
            const unsigned kind=1+((desc.Format-D3DFMT_DXT1)>>24);
            for(UINT y=0;y<h;y+=4)for(UINT x=0;x<w;x+=4){
                auto block=static_cast<const BYTE*>(lock.pBits)+(y/4)*lock.Pitch+(x/4)*(kind==1?8:16);
                pixel::decodeBlock(block,kind,pixels.data()+y*w+x,w,(std::min)(4u,w-x),(std::min)(4u,h-y));
            }
        }else for(UINT j=0;j<h;++j)std::memcpy(pixels.data()+j*w,static_cast<BYTE*>(lock.pBits)+j*lock.Pitch,w*4);
        if(desc.Format==D3DFMT_X8R8G8B8)for(auto& c:pixels)c|=0xff000000;
        return SUCCEEDED(t->lpVtbl->UnlockRect(t,level));
    }
    bool upload(IDirect3DDevice8* d,Entry& e,const std::vector<pixel::Pixels>& chain){
        pixel::Pixels data;
        if(!read(e.src,0,width,height,data) || data!=input)return false;
        const UINT levels=static_cast<UINT>(chain.size());
        const UINT factor=enhance::upscaleEnabled()?4:1;
        D3DSURFACE_DESC desc{};
        if(FAILED(e.src->lpVtbl->GetLevelDesc(e.src,0,&desc)))return false;
        Texture* t{};
        if(FAILED(d->lpVtbl->CreateTexture(d,width*factor,height*factor,levels,0,desc.Format==D3DFMT_X8R8G8B8?desc.Format:D3DFMT_A8R8G8B8,D3DPOOL_MANAGED,&t)))return false;
        UINT w=width*factor,h=height*factor;
        for(UINT l=0;l<levels;++l){
            D3DLOCKED_RECT lock{};
            if(FAILED(t->lpVtbl->LockRect(t,l,&lock,nullptr,0))){
                t->lpVtbl->Release(t);
                return false;
            }
            const auto& pixels=chain[l];
            for(UINT j=0;j<h;++j)std::memcpy(static_cast<BYTE*>(lock.pBits)+j*lock.Pitch,pixels.data()+j*w,w*4);
            if(FAILED(t->lpVtbl->UnlockRect(t,l))){t->lpVtbl->Release(t);return false;}
            w=(std::max)(1u,w/2);h=(std::max)(1u,h/2);
        }
        e.dst=t;
        return true;
    }
public:
    /// Выбирает готовую карту или оставляет оригинал до завершения подготовки.
    Base* select(Base* b){
        if(!b)return b;
        auto t=reinterpret_cast<Texture*>(b);

        for(unsigned i=0;i<count;++i)if(entries[i].src==t)
            return entries[i].dst?reinterpret_cast<Base*>(entries[i].dst):b;
        if(count==entries.size() || task || b->lpVtbl->GetType(b)!=D3DRTYPE_TEXTURE ||
           b->lpVtbl->GetLevelCount(b)<3)return b;
        D3DSURFACE_DESC desc{};
        if(FAILED(t->lpVtbl->GetLevelDesc(t,0,&desc)) || desc.Pool!=D3DPOOL_MANAGED || desc.Usage ||
           (desc.Format!=D3DFMT_X8R8G8B8 && desc.Format!=D3DFMT_A8R8G8B8 && (desc.Format<D3DFMT_DXT1 || desc.Format>D3DFMT_DXT5)) ||
           desc.Width<32 || desc.Height<32 || desc.Width>256 || desc.Height>256)return b;
        pending=count++;
        entries[pending].src=t;
        t->lpVtbl->AddRef(t);
        width=desc.Width;height=desc.Height;
        try{
            if(!read(t,0,width,height,input))return b;
            if(std::none_of(input.begin(),input.end(),[](unsigned x){return x>>24==255;}))return b;
            // Атласы с прозрачным фоном содержат подписи, значки и тонкие сетки.
            // Не подменяем их уровни детализации в режиме без резкости.
            if(enhance::texturesOnly && std::any_of(input.begin(),input.end(),
                [](unsigned pixel){return (pixel>>24)!=255;}))return b;
            enqueue(t);
        }catch(const std::exception&){rse::mode("Texture8Queue",width,height,E_FAIL);}
        return b;
    }
    /// Возвращает исходный объект при чтении привязки приложением.
    void original(Base*& b){
        for(unsigned i=0;b && i<count;++i)if(reinterpret_cast<Base*>(entries[i].dst)==b){
            b->lpVtbl->Release(b);
            b=reinterpret_cast<Base*>(entries[i].src);
            b->lpVtbl->AddRef(b);
            return;
        }
    }
    /// Публикует готовый уровень перед Present без ожидания фонового задания.
    void poll(IDirect3DDevice8* d){
        if(!task || !task->ready.load())return;
        auto done=std::move(task);
        bool ok=false;
        try{ok=!done->chain.empty() && upload(d,entries[pending],done->chain);}
        catch(const std::exception&){ok=false;}
        if(enhance::upscaleEnabled())rse::mode("Texture8x4",width*4,height*4,ok?S_OK:E_FAIL);
    }
    /// Отсоединяет фоновую задачу при уничтожении устройства.
    void clear(){
        task={};
        for(auto& e:entries){
            if(e.dst)e.dst->lpVtbl->Release(e.dst);
            if(e.src)e.src->lpVtbl->Release(e.src);
            e={};
        }
        count=0;
    }
};
}
