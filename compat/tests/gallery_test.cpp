/**
 * Автономно подаёт архивные игровые кадры в тот же D3D11-проход, что и WGC.
 * Записывает примеры с явной маркировкой исходного снимка и режима.
 */
#define NOMINMAX
#include "../launcher/frame_pair.hpp"
#include "../enhance/d3d11.hpp"
#include "frame_source.hpp"
#include <vector>
#include <cstdio>

namespace fs=std::filesystem;
using namespace winrt;
namespace {
void sample(ID3D11Device* device,HWND window,const fs::path& root,const wchar_t* id,const wchar_t* input, bool showcase=false,bool atmosphere=false) {
    UINT w{},h{};
    auto texture=rse::test::frameSource(device,root/input,w,h);
    D3D11_BOX bounds{0,0,0,w,h,1};
    if(!rse::hasFrameContent(device,texture.get(),bounds)) throw hresult_error(E_FAIL);
    rse::enhance::Output output(device,window,w,h,.35f,.20f,.30f,
        atmosphere?.45f:.70f,atmosphere?.10f:.08f,false,atmosphere?.20f:.65f,
        atmosphere?.35f:.45f,atmosphere?.80f:0.f);
    rse::FramePair pair;
    output.draw(texture.get(),{0,0,0,w,h,1},[&](auto* context,auto* before,auto* after){
        auto directory=root/(showcase?L"build/gameplay":L"user-data/compat/screenshots")/id;
        pair.save(context,before,after,directory,
            atmosphere?"Gameplay preview | D3D11 Atmosphere | Sharpness 35 | Color 20 | Edges 30 | Recovery 45 | Light 10 | Surface 20 | Glow 35 | Atmosphere 80":
            std::string(showcase?"Gameplay preview":"Archived screenshot")+" | D3D11 Relief | Sharpness 35 | Color 20 | Edges 30 | Recovery 70 | Light 8 | Surface 65 | Glow 45");
    });
    if(!pair.finish(true)) throw hresult_error(E_FAIL);
    wprintf(L"%s %u x %u saved\n",id,w,h);
}
}
int wmain(int argc,wchar_t** argv) try {
    init_apartment();
    auto root=fs::current_path().parent_path().parent_path();
    com_ptr<ID3D11Device> device;
    check_hresult(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,D3D11_CREATE_DEVICE_BGRA_SUPPORT,
        nullptr,0,D3D11_SDK_VERSION,device.put(),nullptr,nullptr));
    D3D11_TEXTURE2D_DESC blank{};
    blank.Width=blank.Height=8;
    blank.ArraySize=blank.MipLevels=blank.SampleDesc.Count=1;
    blank.Format=DXGI_FORMAT_B8G8R8A8_UNORM;
    UINT black[64]{};
    for(auto& pixel:black) pixel=0xff000000;
    D3D11_SUBRESOURCE_DATA init{black,32,0};
    com_ptr<ID3D11Texture2D> empty;
    check_hresult(device->CreateTexture2D(&blank,&init,empty.put()));
    if(rse::hasFrameContent(device.get(),empty.get(),{0,0,0,8,8,1})) return 1;
    if(argc==2 && std::wstring_view(argv[1])==L"--check") {
        black[4*8+3]=0xff000080;
        com_ptr<ID3D11Texture2D> lit;
        check_hresult(device->CreateTexture2D(&blank,&init,lit.put()));
        if(!rse::hasFrameContent(device.get(),lit.get(),{0,0,0,8,8,1})) return 1;
        auto test=CreateWindowW(L"STATIC",L"RSE reconstruction",WS_POPUP,0,0,8,8,nullptr,nullptr,GetModuleHandle(nullptr),nullptr);
        check_bool(test!=nullptr);
        {
            rse::enhance::Output output(device.get(),test,8,8,.1f,.1f,.2f,.3f,.2f,false,.1f,.1f,.1f,.1f,2);
            if(!output.hasHistory()) return 1;
            output.render(empty.get(),{0,0,0,8,8,1});
            if(output.usedTemporal()) return 1;
            for(int i=0;i<40;++i) output.render(lit.get(),{0,0,0,8,8,1});
            if(!output.usedTemporal()) return 1;
            Sleep(125);
            output.render(empty.get(),{0,0,0,8,8,1});
            if(output.usedTemporal()) return 1;
            check_hresult(device->GetDeviceRemovedReason());
        }
        {
            // Две диагональные ячейки и штрих нативного разрешения в том же кадре.
            for(unsigned y=0;y<8;++y) for(unsigned x=0;x<8;++x)
                black[8*y+x]=((x/2==1 && y<2) || (y/2==1 && x<2))?0xffc8c8c8:0xff282828;
            black[6*8+6]=0xfff0f0f0;
            com_ptr<ID3D11Texture2D> pattern;
            check_hresult(device->CreateTexture2D(&blank,&init,pattern.put()));
            rse::enhance::Output output(device.get(),test,8,8,0,0,0,0,0,false,0,0,0,0,3);
            bool valid=false;
            output.draw(pattern.get(),{0,0,0,8,8,1},[&](auto* ctx,auto*,auto* after) {
                auto desc=blank;
                desc.Usage=D3D11_USAGE_STAGING;
                desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
                com_ptr<ID3D11Texture2D> copy;
                check_hresult(device->CreateTexture2D(&desc,nullptr,copy.put()));
                ctx->CopyResource(copy.get(),after);
                D3D11_MAPPED_SUBRESOURCE pixels{};
                check_hresult(ctx->Map(copy.get(),0,D3D11_MAP_READ,0,&pixels));
                auto read=[&](unsigned p){return static_cast<BYTE*>(pixels.pData)[p*(pixels.RowPitch+4)];};
                printf("D3D11 grid corner %d stroke %d\n",read(2),read(6));
                valid=read(2)>=112 && read(2)<=115 && read(3)==40 && read(6)==240;
                ctx->Unmap(copy.get(),0);
            });
            if(!valid) return 1;
        }
        DestroyWindow(test);
        puts("D3D11 black frame guard and temporal rendering passed");
        return 0;
    }
    auto window=CreateWindowW(L"STATIC",L"RSE gallery test",WS_POPUP,0,0,640,480,nullptr,nullptr,GetModuleHandle(nullptr),nullptr);
    check_bool(window!=nullptr);
    const bool atmosphere=argc==4 && std::wstring_view(argv[1])==L"--atmosphere";
    if(atmosphere || (argc==4 && std::wstring_view(argv[1])==L"--sample")) {
        std::wstring id=argv[2];
        if(id.empty() || id.find_first_not_of(L"abcdefghijklmnopqrstuvwxyz0123456789-")!=std::wstring::npos) return 2;
        sample(device.get(),window,root,id.c_str(),argv[3],true,atmosphere);
        DestroyWindow(window);
        return 0;
    }
    if(argc==3) {
        std::wstring app=argv[1];
        if(app.empty() || app.find_first_not_of(L"0123456789")!=std::wstring::npos) return 2;
        auto id=L"steam-"+app;
        sample(device.get(),window,root,id.c_str(),argv[2]);
        DestroyWindow(window);
        return 0;
    }
    sample(device.get(),window,root,L"generals",L"docs/compat/generals.png");
    sample(device.get(),window,root,L"emperor",L"docs/compat/emperor.png");
    sample(device.get(),window,root,L"doom",L"docs/doom95-e1m1.png");
    sample(device.get(),window,root,L"quake2",L"docs/quake2-1280.png");
    sample(device.get(),window,root,L"quake3",L"user-data/compat/comparison/before.png");
    DestroyWindow(window);
    return 0;
} catch(const hresult_error& error) {
    wprintf(L"Gallery failed %08x %s\n",unsigned(error.code().value),error.message().c_str());
    return 1;
}
