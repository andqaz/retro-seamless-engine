/**
 * Каталог совместимости встроенных движков RSE. Для выбора профиля проверяет
 * файлы рядом с EXE, версию набора данных и архитектуру модулей Win32.
 */
#define NOMINMAX
#include <windows.h>
#include <fstream>
#include <winrt/base.h>
#include "preparation.hpp"

namespace fs=std::filesystem;
namespace {
struct Rule {
    const wchar_t* id;
    const wchar_t* entry;
    const wchar_t* files[5];
};

constexpr Rule rules[]{
    {L"zero",L"generalszh.exe",{L"INIZH.big",L"game.dat"}},
    {L"generals",L"game.dat",{L"generals.exe",L"INI.big"}},
    {L"emperor",L"Emperor.exe",{L"Game.exe",L"Emperor.dat"}},
    {L"quake3",L"quake3.exe",{L"baseq3/pak0.pk3"}},
    {L"doom",L"uzdoom.exe",{L"DOOM.WAD",L"uzdoom.pk3",L"game_support.pk3"}},
    {L"quake",L"ironwail.exe",{L"id1/pak0.pak",L"ironwail.pak"}},
    {L"quake2",L"yquake2.exe",{L"baseq2/pak0.pak",L"baseq2/game.dll",L"ref_gl3.dll"}},
    {L"ut99",L"System/UnrealTournament.exe",{L"System/D3D9Drv.dll",L"System/Core.dll"}},
    {L"dune",L"DUNE2000.EXE",{L"DUNE2000.DAT",L"ddraw.dll"}},
    {L"cnc",L"vanillatd.exe",{L"CONQUER.MIX",L"LOCAL.MIX"}},
};

bool present(const fs::path& file) {
    std::error_code ec;
    return fs::is_regular_file(file,ec) && fs::file_size(file,ec)>0 && !ec;
}

WORD machine(const fs::path& file) {
    std::ifstream input(file,std::ios::binary);
    IMAGE_DOS_HEADER dos{};
    DWORD signature{};
    IMAGE_FILE_HEADER header{};
    if(!input.read(reinterpret_cast<char*>(&dos),sizeof(dos)) || dos.e_magic!=IMAGE_DOS_SIGNATURE ||
       dos.e_lfanew<0 || !input.seekg(dos.e_lfanew) ||
       !input.read(reinterpret_cast<char*>(&signature),sizeof(signature)) || signature!=IMAGE_NT_SIGNATURE ||
       !input.read(reinterpret_cast<char*>(&header),sizeof(header))) return 0;
    if(!(header.Characteristics&IMAGE_FILE_EXECUTABLE_IMAGE)) return 0;
    const bool dll=!_wcsicmp(file.extension().c_str(),L".dll");
    return dll==bool(header.Characteristics&IMAGE_FILE_DLL)?header.Machine:0;
}
}

namespace rse {
fs::path preparedExecutable(std::wstring_view id) {
    for(const auto& rule:rules) if(rule.id==id) return rule.entry;
    return {};
}

std::vector<ModulePair> gameModules(std::wstring_view id) {
    if(id==L"generals" || id==L"zero") return {{L"d3d8.dll",L"d3d8.dll"}};
    if(id==L"emperor") return {{L"d3drm.dll",L"d3drm.dll"},{L"rse7.dll",L"ddraw.dll"}};
    if(id==L"quake3") return {{L"rsegl.dll",L"rsegl.dll"}};
    return {};
}

void deployModules(std::wstring_view id,const fs::path& modules,const fs::path& dir) {
    for(const auto& [from,to]:gameModules(id)) {
        const auto src=modules/from;
        if(machine(src)!=IMAGE_FILE_MACHINE_I386)
            throw winrt::hresult_error(E_FAIL,winrt::hstring(L"Missing or incompatible RSE module: "+from+L". Extract the complete RSE package."));
        if(!CopyFileW(src.c_str(),(dir/to).c_str(),FALSE)) winrt::throw_last_error();
    }
}

Installation detectInstallation(const fs::path& exe) {
    if(!exe.is_absolute() || exe.root_name().wstring().size()!=2) return {};
    auto root=exe.parent_path();
    auto named=[&](const wchar_t* name){return !_wcsicmp(exe.filename().c_str(),name);};
    const bool classicQuake=named(L"quake.exe") || named(L"glquake.exe") ||
        named(L"winquake.exe") || named(L"vquake.exe") || named(L"qlaunch.exe");
    for(const auto& rule:rules) {
        const std::wstring id=rule.id;
        if(id==L"quake" && classicQuake && present(root/L"id1/pak0.pak")) {
            if(!present(root/L"ironwail.exe") || !present(root/L"ironwail.pak"))
                return {L"",root,exe,L"Quake: Ironwail.exe + ironwail.pak + SDL2.dll"};
        }
        const fs::path entry=rule.entry;
        bool matches=named(entry.filename().c_str()) ||
            (id==L"quake" && classicQuake && present(root/L"id1/pak0.pak"));
        if(named(L"generals.exe")) {
            const bool zero=present(root/L"INIZH.big");
            matches=id==(zero?L"zero":L"generals");
        }
        if(!matches) continue;
        if(id==L"ut99") {
            if(_wcsicmp(root.filename().c_str(),L"System")) return {};
            root=root.parent_path();
        }
        Installation result{id,root,exe,{}};
        auto require=[&](const fs::path& path){
            if(result.issue.empty() && !present(root/path)) result.issue=L"Missing "+path.wstring();
        };
        require(entry);
        for(auto file:rule.files) if(file) require(file);
        if(id==L"quake3") for(int i=1;i<=8;++i) require(L"baseq3/pak"+std::to_wstring(i)+L".pk3");
        if(id==L"ut99") {
            if(!present(root/L"System/User.ini")) require(L"System/DefUser.ini");
            if(!present(root/L"System/UnrealTournament.ini")) require(L"System/Default.ini");
        }
        if(!result.issue.empty()) return result;
        const auto arch=machine(root/entry);
        if(arch!=IMAGE_FILE_MACHINE_I386 && arch!=IMAGE_FILE_MACHINE_AMD64)
            result.issue=L"Unsupported executable format";
        else if(id==L"quake" && machine(root/L"SDL2.dll")!=arch)
            result.issue=L"Missing or incompatible SDL2.dll";
        else if(!gameModules(id).empty() && (arch!=IMAGE_FILE_MACHINE_I386 ||
                (id==L"emperor" && machine(root/L"Game.exe")!=IMAGE_FILE_MACHINE_I386)))
            result.issue=L"This compatibility profile needs a 32-bit game";
        return result;
    }
    if(named(L"doom95.exe") || named(L"quake.exe") || named(L"glquake.exe") || named(L"quake2.exe")) {
        const auto engine=named(L"doom95.exe")?L"UZDoom":named(L"quake2.exe")?L"Yamagi Quake II":L"Ironwail";
        return {L"",root,exe,std::wstring(L"Enhanced profile requires ")+engine+L" with your game data"};
    }
    return {};
}

std::wstring packFolder(bool mesh,bool skins,bool world) {
    if(world) return skins?(mesh?L"rsemax":L"rseworldhd"):(mesh?L"rseworldmesh":L"rseworld");
    return skins?(mesh?L"rsefull":L"rsehd"):L"rsemesh";
}

std::wstring missingPacks(const fs::path& folder,std::wstring_view id,bool mesh,bool skins,bool world) {
    if((!mesh && !skins && !world) || (id!=L"quake2" && id!=L"quake3")) return {};
    auto dir=folder/packFolder(mesh,skins,world);
    std::wstring missing;
    auto inspect=[&](bool requested,std::wstring file) {
        file+=id==L"quake3"?L".pk3":L".pkz";
        if(requested && !present(dir/file)) {
            if(!missing.empty()) missing+=L", ";
            missing+=file;
        }
    };
    inspect(mesh,L"rse-models");
    inspect(skins,L"rse-textures");
    inspect(world,L"rse-world");
    return missing;
}

unsigned availablePacks(const fs::path& folder,std::wstring_view id,bool mesh,bool skins,bool world) {
    if(id!=L"quake2" && id!=L"quake3") return 0;
    const unsigned requested=(mesh?1u:0u)|(skins?2u:0u)|(world?4u:0u);
    // При равном числе пакетов отдаём предпочтение обработанной геометрии.
    for(unsigned mask:{7u,3u,5u,6u,1u,2u,4u})
        if((requested&mask)==mask && missingPacks(folder,id,mask&1,mask&2,mask&4).empty()) return mask;
    return 0;
}

bool sameInstallation(const fs::path& folder,const fs::path& exe) {
    std::error_code ec;
    if(fs::equivalent(folder,exe.parent_path(),ec) || fs::equivalent(folder/L"System",exe.parent_path(),ec)) return true;
    std::ifstream stream(folder/L".rse-source",std::ios::binary);
    std::string path;
    if(!stream || std::getline(stream,path).fail() || path.size()>131072) return false;
    const fs::path saved(winrt::to_hstring(path).c_str());
    if(!_wcsicmp(saved.c_str(),exe.c_str())) return true;
    // Разные загрузчики одной установки используют общие архивы Quake.
    return folder.filename()==L"quake" && fs::equivalent(saved.parent_path(),exe.parent_path(),ec)
        && detectInstallation(exe).id==L"quake";
}
}
