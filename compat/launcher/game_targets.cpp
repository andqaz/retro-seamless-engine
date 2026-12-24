/**
 * Перечень файлов, которые меняют run, engines, controls, sage_camera
 * и network_files. Не включает сохранения, архивы игр и файлы Steam.
 */
#define NOMINMAX
#include <windows.h>
#include <shlobj.h>
#include "game_changes.hpp"

namespace fs=std::filesystem;
std::vector<fs::path> rse::gameTargets(const fs::path& data,const std::wstring& id) {
    const auto dir=data/id;
    std::vector<fs::path> files;
    auto add=[&](const fs::path& path){ files.push_back(dir/path); };
    auto network=[&](const fs::path& path){
        files.push_back(path);
        files.emplace_back(path.wstring()+L".rse-network.bak");
    };
    if(id==L"generals" || id==L"zero") {
        add(L"Data/INI/GameData.ini");
        add(L"rse-camera.generated");
        add(L"d3d8.dll");
        wchar_t docs[MAX_PATH]{};
        winrt::check_hresult(SHGetFolderPathW(nullptr,CSIDL_PERSONAL,nullptr,SHGFP_TYPE_CURRENT,docs));
        network(fs::path(docs)/(id==L"zero"?L"Command and Conquer Generals Zero Hour Data/Options.ini":
                                              L"Command and Conquer Generals Data/Options.ini"));
    } else if(id==L"emperor") {
        add(L"screenres.ini");
        add(L"ddraw.dll");
        add(L"d3drm.dll");
        wchar_t host[MAX_COMPUTERNAME_LENGTH+1]{};
        DWORD count=DWORD(std::size(host));
        winrt::check_bool(GetComputerNameW(host,&count));
        network(dir/(std::wstring(L"nics_")+host+L".ini"));
    } else if(id==L"dune") add(L"ddraw.ini");
    else if(id==L"ut99") {
        for(auto name:{L"System/UnrealTournament.ini",L"System/User.ini",L"rse-keys.txt",
                       L"System/UnrealTournament.ini.rse-original",L"System/User.rse-original.ini"}) add(name);
    } else if(id==L"quake" || id==L"quake2" || id==L"quake3" || id==L"doom") {
        auto sub=id==L"quake"?L"id1/":id==L"quake2"?L"baseq2/":id==L"quake3"?L"baseq3/":L"";
        auto original=id==L"quake"?L"ironwail.cfg":id==L"quake2"?L"config.cfg":id==L"quake3"?L"q3config.cfg":L"rse.ini";
        add(L"rse-keys.txt");
        add(std::wstring(sub)+L"rseinput.cfg");
        add(std::wstring(sub)+original+L".rse-original");
        if(id==L"doom") add(L"rse-effects.ini");
        if(id==L"quake") add(L"id1/rsevideo.cfg");
        if(id==L"quake3") {
            add(L"rsegl.dll");
            for(auto mod:{L"rselight",L"rsemax",L"rseworldhd",L"rseworldmesh",L"rseworld",
                          L"rsefull",L"rsehd",L"rsemesh"})
                add(fs::path(mod)/L"scripts/rse_projection.shader");
        }
    }
    return files;
}
