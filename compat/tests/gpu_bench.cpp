/**
 * Измеряет GPU-время копирования и обработки архивного кадра оконным фильтром.
 * Временные метки считываются после серии. Захват и Present в неё не входят.
 */
#define NOMINMAX
#include "../enhance/d3d11.hpp"
#include "../launcher/graphics_presets.hpp"
#include "frame_source.hpp"
#include <algorithm>
#include <cstdio>

using namespace winrt;
namespace {
constexpr unsigned warmup=40, samples=200;

template<class T>
T readQuery(ID3D11DeviceContext* context,ID3D11Query* query) {
    T value{};
    auto deadline=GetTickCount64()+10000;
    for(;;) {
        auto hr=context->GetData(query,&value,sizeof(value),D3D11_ASYNC_GETDATA_DONOTFLUSH);
        check_hresult(hr);
        if(hr==S_OK) return value;
        if(GetTickCount64()>deadline) throw hresult_error(HRESULT_FROM_WIN32(ERROR_TIMEOUT));
        Sleep(1);
    }
}

double measure(ID3D11Device* device,HWND window,const std::filesystem::path& file,UINT width,UINT height,
               rse::Quality quality,int reconstruction=0,bool lighting=false) {
    auto profile=rse::presetFor(Game(L"local-1",L"",L"",L""),quality);
    UINT w{},h{};
    auto texture=rse::test::frameSource(device,file,w,h,width,height);
    rse::enhance::Output filter(device,window,w,h,profile.detail*.01f,profile.color*.01f,
        profile.edges*.01f,profile.recovery*.01f,profile.light*.01f,false,profile.surface*.01f,
        profile.glow*.01f,profile.atmosphere*.01f,profile.geometry*.01f,reconstruction,lighting);
    auto query=[device](D3D11_QUERY kind) {
        D3D11_QUERY_DESC desc{kind,0};
        com_ptr<ID3D11Query> result;
        check_hresult(device->CreateQuery(&desc,result.put()));
        return result;
    };
    auto interval=query(D3D11_QUERY_TIMESTAMP_DISJOINT);
    std::array<com_ptr<ID3D11Query>,samples+1> marks;
    for(auto& mark:marks) mark=query(D3D11_QUERY_TIMESTAMP);
    com_ptr<ID3D11DeviceContext> ctx;
    device->GetImmediateContext(ctx.put());
    const D3D11_BOX box{0,0,0,w,h,1};
    for(unsigned i=0;i<warmup;++i) filter.render(texture.get(),box);
    if(reconstruction && !filter.usedNeural()) throw hresult_error(E_FAIL,L"Neural pass inactive");
    ctx->Begin(interval.get());
    ctx->End(marks[0].get());
    for(unsigned i=1;i<=samples;++i) {
        filter.render(texture.get(),box);
        ctx->End(marks[i].get());
    }
    ctx->End(interval.get());
    if(reconstruction && (!filter.usedNeural() || (reconstruction==2 && !filter.usedTemporal())))
        throw hresult_error(E_FAIL,L"Adaptive fallback during measurement");
    ctx->Flush();
    auto range=readQuery<D3D11_QUERY_DATA_TIMESTAMP_DISJOINT>(ctx.get(),interval.get());
    if(range.Disjoint || !range.Frequency) throw hresult_error(E_FAIL,L"Unstable GPU clock");
    auto last=readQuery<UINT64>(ctx.get(),marks[0].get());
    std::array<double,samples> ms{};
    for(unsigned i=0;i<samples;++i) {
        auto next=readQuery<UINT64>(ctx.get(),marks[i+1].get());
        if(next<=last) throw hresult_error(E_FAIL,L"Invalid GPU timestamps");
        ms[i]=1000.*double(next-last)/double(range.Frequency);
        last=next;
    }
    std::sort(ms.begin(),ms.end());
    std::printf("%ux%u %-8s p50=%.4f p95=%.4f p99=%.4f ms\n",w,h,
        lighting?"Lumen2":reconstruction==2?"Motion":reconstruction==1?"Neural":quality==rse::Quality::Balanced?"Balanced":"Maximum",ms[99],ms[189],ms[197]);
    ctx->ClearState();
    return ms[189];
}
}

int wmain(int argc,wchar_t** argv) try {
    if(argc<2) return 2;
    init_apartment();
    com_ptr<ID3D11Device> device;
    check_hresult(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,D3D11_CREATE_DEVICE_BGRA_SUPPORT,
        nullptr,0,D3D11_SDK_VERSION,device.put(),nullptr,nullptr));
    com_ptr<IDXGIAdapter> adapter;
    check_hresult(device.as<IDXGIDevice>()->GetAdapter(adapter.put()));
    DXGI_ADAPTER_DESC desc{};
    check_hresult(adapter->GetDesc(&desc));
    std::printf("%ls\n",desc.Description);
    auto window=CreateWindowW(L"STATIC",L"RSE GPU benchmark",WS_POPUP,0,0,640,480,nullptr,nullptr,GetModuleHandle(nullptr),nullptr);
    check_bool(window!=nullptr);
    bool passed=true;
    for(int i=1;i<argc;++i) {
        std::printf("%ls\n",argv[i]);
        measure(device.get(),window,argv[i],1920,1440,rse::Quality::Maximum,1);
        measure(device.get(),window,argv[i],1920,1440,rse::Quality::Maximum,1,true);
        for(unsigned w:{1920u,2560u}) {
            auto p95=measure(device.get(),window,argv[i],w,w*9/16,rse::Quality::Balanced);
            if(p95>(w==1920?1.:2.)) passed=false;
            measure(device.get(),window,argv[i],w,w*9/16,rse::Quality::Maximum);
            measure(device.get(),window,argv[i],w,w*9/16,rse::Quality::Maximum,1);
            measure(device.get(),window,argv[i],w,w*9/16,rse::Quality::Maximum,2);
        }
    }
    DestroyWindow(window);
    return passed?0:1;
} catch(hresult_error const& error) {
    std::fprintf(stderr,"GPU benchmark failed: %08x %ls\n",unsigned(error.code().value),error.message().c_str());
    return 2;
}
