/**
 * Передаёт параметры профиля в реестр Westwood и пользовательский INI SAGE.
 * Сохраняет посторонние строки и заменяет INI только после успешной записи.
 */
#define NOMINMAX
#include "native_graphics.hpp"
#include <shlobj.h>
#include <winrt/base.h>
#include <fstream>

namespace rse::native {
namespace fs=std::filesystem;
using namespace winrt;
Engine identify(const Game& g) {
    if(g.id==L"emperor")return Engine::Emperor;
    if(g.id==L"generals")return Engine::Generals;
    if(g.id==L"zero")return Engine::Zero;
    if(!g.external() && (g.id==L"quake" || g.id==L"quake2" || g.id==L"doom" || g.id==L"quake3"))
        return Engine::PortableGL;
    if(g.executable.empty())return Engine::Unknown;
    auto dir=g.steamId?g.executable:g.executable.parent_path();
    auto has=[&](LPCWSTR name){std::error_code ec;return fs::is_regular_file(dir/name,ec);};
    if(has(L"Emperor.dat") && has(L"Game.exe") && has(L"Emperor.exe"))return Engine::Emperor;
    if(has(L"generalszh.exe") && has(L"INIZH.big"))return Engine::Zero;
    if(has(L"generals.exe") && has(L"INI.big"))return Engine::Generals;
    return Engine::Unknown;
}
namespace {
void emperorDisplay(unsigned w,unsigned h,int quality) {
    HKEY raw{};
    check_win32(RegCreateKeyExW(HKEY_CURRENT_USER,
        LR"(Software\Classes\VirtualStore\MACHINE\SOFTWARE\WOW6432Node\Westwood\Emperor\Options\Graphics)",
        0,nullptr,0,KEY_SET_VALUE,nullptr,&raw,nullptr));
    auto write=[&](LPCWSTR key,unsigned n) {
        const auto text=std::to_wstring(n);
        auto status=RegSetValueExW(raw,key,0,REG_SZ,reinterpret_cast<const BYTE*>(text.c_str()),
                                    DWORD((text.size()+1)*sizeof(wchar_t)));
        if(status!=ERROR_SUCCESS) { RegCloseKey(raw); check_win32(status); }
    };
    write(L"ScreenWidth",w);
    write(L"ScreenHeight",h);
    write(L"ColorDepth",32);
    if(quality>0) {
        const auto lod=unsigned(quality-1);
        write(L"GraphicsLOD",4);
        write(L"ModelLOD",lod);
        write(L"TerrainLOD",lod);
        write(L"EffectLOD",lod);
        write(L"TextureLOD",2-lod);
        write(L"ShadowQuality",lod);
        write(L"Shadows",lod!=0);
        write(L"MultiTexture",1);
        write(L"HardwareTL",1);
        write(L"LimitTo16BitTex",0);
    }
    RegCloseKey(raw);
}
void sageDisplay(bool zero,int w,int h,int quality) {
    wchar_t docs[MAX_PATH]{};
    check_hresult(SHGetFolderPathW(nullptr,CSIDL_PERSONAL,nullptr,SHGFP_TYPE_CURRENT,docs));
    auto dir=fs::path(docs)/(zero?L"Command and Conquer Generals Zero Hour Data":L"Command and Conquer Generals Data");
    fs::create_directories(dir);
    auto path=dir/L"Options.ini";
    std::ifstream input(path);
    if(!input && fs::exists(path))throw hresult_access_denied();
    std::string data,line;
    while(std::getline(input,line)) {
        auto eq=line.find('=');
        if(eq!=std::string::npos) {
            auto key=line.substr(0,eq);
            key.erase(0,key.find_first_not_of(" \t"));
            key.erase(key.find_last_not_of(" \t")+1);
            if(!_stricmp(key.c_str(),"Resolution") || (quality && (!_stricmp(key.c_str(),"StaticGameLOD") ||
                !_stricmp(key.c_str(),"IdealStaticGameLOD"))))continue;
        }
        data+=line+"\n";
    }
    if(input.bad())throw hresult_error(E_FAIL,L"Cannot read Options.ini");
    input.close();
    auto tmp=dir/L"Options.ini.rse-tmp";
    std::ofstream out(tmp);
    out<<"Resolution = "<<w<<" "<<h<<"\n";
    if(quality) {
        const char* level=quality==3?"High":quality==2?"Medium":"Low";
        out<<"StaticGameLOD = "<<level<<"\nIdealStaticGameLOD = "<<level<<"\n";
    }
    out<<data;
    out.close();
    if(!out)throw hresult_error(E_FAIL,L"Cannot write Options.ini");
    check_bool(MoveFileExW(tmp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH));
}
}
int samples(const Game& g) {
    return g.engineQuality==2?0:g.engineQuality==3?2:4;
}
void apply(const Game& g,const fs::path& folder) {
    auto engine=identify(g);
    if(engine==Engine::Unknown || engine==Engine::PortableGL)return;
    const auto [w,h]=g.viewport();
    int quality=g.engineQuality-1;
    if(quality<0)quality=g.quality==Quality::High || g.quality==Quality::Maximum || g.quality==Quality::CleanMax?3:0;
    if(engine!=Engine::Emperor) {
        sageDisplay(engine==Engine::Zero,w,h,quality);
        return;
    }
    // Игра сбрасывает VirtualStore при оценке оборудования. Встроенный
    // screenres.ini имеет приоритет в меню и непосредственно в бою.
    const int logical=g.id==L"emperor" && g.optimize?std::min(w,h*4/3):w;
    if(logical>3840 || h>1536 || logical<640 || h<480)
        throw hresult_invalid_argument(L"Display mode unavailable. Select a supported resolution.");
    auto path=folder/L"screenres.ini";
    auto tmp=folder/L"screenres.ini.rse-tmp";
    std::ofstream out(tmp);
    out<<logical<<" "<<h<<" 32\n";
    out.close();
    if(!out)throw hresult_error(E_FAIL,L"Cannot write screenres.ini");
    if(fs::exists(path) && !fs::exists(folder/L"screenres.ini.rse-original"))
        fs::copy_file(path,folder/L"screenres.ini.rse-original");
    check_bool(MoveFileExW(tmp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH));
    emperorDisplay(logical,h,quality);
}
}
