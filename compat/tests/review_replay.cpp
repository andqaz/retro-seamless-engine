/**
 * Повторный проход RSE по оригиналам галереи. Читает PNG через WIC
 * и передаёт их штатному D3D11-фильтру. Результат остаётся в отдельной
 * папке до проверки размеров, исходного кадра и настроек.
 */
#define NOMINMAX
#include "../launcher/frame_pair.hpp"
#include "../enhance/d3d11.hpp"
#include "frame_source.hpp"
#include <fstream>
#include <iostream>

namespace fs=std::filesystem;
namespace {
constexpr char caption[]="D3D11 | Sharpness 12 | Color 25 | Edges 30 | Recovery 24 | Light 36 | Surface 14 | Glow 40 | Atmosphere 80 | Geometry 58 | Reconstruction 1";

void replay(ID3D11Device* device,HWND window,const fs::path& scene,const fs::path& target,bool neural,bool lighting) {
    std::ifstream input(scene/"settings.txt");
    std::string config;
    std::getline(input,config);
    UINT w{},h{};
    auto frame=rse::test::frameSource(device,scene/"before.png",w,h);
    if(!neural && config!=std::to_string(w)+" x "+std::to_string(h)+"  |  "+caption)
        throw std::runtime_error("Unexpected dimensions or profile");
    rse::enhance::Output output(device,window,w,h,.12f,.25f,.30f,.24f,.36f,false,.14f,.40f,.80f,.58f,1,lighting);
    rse::FramePair pair;
    output.draw(frame.get(),{0,0,0,w,h,1},[&](auto* context,auto* before,auto* after){
        if(neural && !output.usedNeural())throw std::runtime_error("Neural GPU pass inactive");
        pair.save(context,before,after,target/scene.filename(),std::string(caption)+(lighting?" | Lumen 2 Screen":"")+(output.usedNeural()?" | Neural | RGB generator":""));
    });
    if(!pair.finish(true)) throw std::runtime_error("No frame pair");
    std::cout<<scene.filename().string()<<" OK\n";
}
}

/// Принимает папку исходных сцен и новый каталог результатов. При ошибке возвращает 1.
int wmain(int argc,wchar_t** argv) try {
    const bool lighting=argc==4 && std::wstring_view(argv[3])==L"--lumen";
    const bool neural=lighting || argc==4 && std::wstring_view(argv[3])==L"--neural";
    if((!neural && argc!=3) || fs::exists(argv[2])) return 2;
    winrt::init_apartment();
    winrt::com_ptr<ID3D11Device> device;
    winrt::check_hresult(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,D3D11_CREATE_DEVICE_BGRA_SUPPORT,
        nullptr,0,D3D11_SDK_VERSION,device.put(),nullptr,nullptr));
    auto window=CreateWindowW(L"STATIC",L"RSE review",WS_POPUP,0,0,1920,1080,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    winrt::check_bool(window!=nullptr);
    {
        for(const auto& entry:fs::directory_iterator(argv[1]))
            // Свежие запуски могут использовать проекции и Z-буфер WGL.
            // Их нельзя воспроизвести по одному PNG с помощью D3D11.
            if(entry.is_directory() && !entry.path().filename().wstring().ends_with(L"-live"))
                replay(device.get(),window,entry.path(),argv[2],neural,lighting);
    }
    DestroyWindow(window);
    return 0;
} catch(const winrt::hresult_error& error) {
    std::wcerr<<error.message().c_str()<<L"\n";
    return 1;
} catch(const std::exception& error) {
    std::cerr<<error.what()<<"\n";
    return 1;
}
