/**
 * Обнаружение библиотек Steam и запуск по числовому AppID.
 * Читает только поля установки из libraryfolders.vdf и appmanifest_*.acf.
 * Не изменяет файлы клиента и не запрашивает установку отсутствующих игр.
 */
#define NOMINMAX
#include <windows.h>
#include <shellapi.h>
#include <winrt/base.h>
#include <algorithm>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <charconv>
#include "steam_library.hpp"
#include "xray_lighting.hpp"

namespace rse::steam {
namespace fs=std::filesystem;
namespace {
fs::path client() {
    wchar_t path[32768]{};
    DWORD bytes=sizeof(path);
    if(RegGetValueW(HKEY_CURRENT_USER,L"Software\\Valve\\Steam",L"SteamPath",
                    RRF_RT_REG_SZ,nullptr,path,&bytes)!=ERROR_SUCCESS) return {};
    return path;
}

// В файлах Valve используются пары в кавычках с экранированными разделителями пути.
template<class Callback> void readFields(const fs::path& file,Callback field) {
    std::ifstream stream(file);
    std::string line;
    while(std::getline(stream,line)) {
        std::istringstream input(line);
        std::string key,value;
        if(input>>std::quoted(key)>>std::quoted(value)) field(key,value);
    }
}
unsigned number(const std::string& value) {
    unsigned n{};
    auto end=value.data()+value.size();
    auto result=std::from_chars(value.data(),end,n);
    return result.ec==std::errc{} && result.ptr==end?n:0;
}
Entry parse(const fs::path& file) {
    Entry entry;
    unsigned flags=0;
    fs::path leaf;
    readFields(file,[&](const auto& key,const auto& value){
        if(key=="appid") entry.appId=number(value);
        if(key=="name") entry.title=winrt::to_hstring(value);
        if(key=="StateFlags") flags=number(value);
        if(key=="installdir") leaf=winrt::to_hstring(value).c_str();
    });
    std::error_code ec;
    if(!entry.appId || entry.appId==228980 || flags!=4 || entry.title.empty() ||
       leaf.empty() || leaf.has_parent_path() || leaf==L"." || leaf==L".." ||
       file.filename()!=L"appmanifest_"+std::to_wstring(entry.appId)+L".acf") return {};
    entry.folder=(file.parent_path()/L"common"/leaf).lexically_normal();
    if(!fs::is_directory(entry.folder,ec)) return {};
    return entry;
}
}

CachedArt cachedArt(unsigned appId,fs::path cache) {
    CachedArt result;
    if(!appId)return result;
    if(cache.empty()) {
        const auto root=client();
        if(root.empty())return result;
        cache=root/L"appcache/librarycache";
    }
    const auto id=std::to_wstring(appId);
    std::error_code ec;
    auto consider=[&](fs::path& target,const fs::path& path) {
        if(!fs::is_regular_file(path,ec))return;
        const auto time=fs::last_write_time(path,ec);
        if(!ec && (target.empty() || time>fs::last_write_time(target,ec)))target=path;
    };
    auto inspect=[&](const fs::path& dir,const std::wstring& prefix) {
        consider(result.cover,dir/(prefix+L"library_600x900.jpg"));
        consider(result.hero,dir/(prefix+L"library_hero.jpg"));
        consider(result.header,dir/(prefix+L"header.jpg"));
        consider(result.header,dir/(prefix+L"library_header.jpg"));
    };
    inspect(cache,id+L"_");
    inspect(cache/id,L"");
    // Новые приложения хранят каждую картинку в своей папке с хешем.
    for(fs::directory_iterator it(cache/id,ec),end;it!=end;it.increment(ec)) {
        const auto& path=it->path();
        const auto stem=path.stem().wstring();
        if(stem.size()!=40 || stem.find_first_not_of(L"0123456789abcdefABCDEF")!=std::wstring::npos)continue;
        const auto flags=GetFileAttributesW(path.c_str());
        if(flags==INVALID_FILE_ATTRIBUTES || (flags&FILE_ATTRIBUTE_REPARSE_POINT))continue;
        if(flags&FILE_ATTRIBUTE_DIRECTORY)inspect(path,L"");
        else if(path.extension()==L".jpg")consider(result.icon,path);
    }
    return result;
}

fs::path artwork(unsigned appId,bool banner) {
    const auto art=cachedArt(appId);
    const auto& file=banner?art.hero:art.cover;
    return file.empty()?art.header:file;
}

std::vector<Entry> installed(fs::path root) {
    if(root.empty()) root=client();
    if(root.empty()) return {};
    std::vector<fs::path> paths{root};
    readFields(root/L"steamapps/libraryfolders.vdf",[&](const auto& key,const auto& value){
        if(key!="path") return;
        fs::path path(winrt::to_hstring(value).c_str());
        if(path.is_absolute() && path.root_name().native().size()==2 && path!=root)
            paths.push_back(path);
    });
    std::vector<Entry> entries;
    for(const auto& path:paths) {
        std::error_code ec;
        for(fs::directory_iterator it(path/L"steamapps",ec);!ec && it!=fs::directory_iterator();it.increment(ec)) {
            const auto& file=it->path();
            if(file.extension()!=L".acf" || !file.filename().native().starts_with(L"appmanifest_")) continue;
            auto entry=parse(file);
            if(entry.appId && std::none_of(entries.begin(),entries.end(),[&](const Entry& e){return e.appId==entry.appId;}))
                entries.push_back(std::move(entry));
        }
    }
    std::sort(entries.begin(),entries.end(),[](auto& a,auto& b){return a.title<b.title;});
    return entries;
}
std::wstring options(unsigned id,bool filter,int width,int height,int fps,bool showcase,ScreenMode mode) {
    const bool valve=id==10 || id==70;
    const bool source=id==280 || id==220;
    if(showcase && !valve) throw winrt::hresult_invalid_argument(L"No test scene for this Steam game.");
    if(!valve && !source && id!=24790) return {};
    std::wstring result;
    if(filter || width>0) {
        if(width<640 || height<480 || width>16384 || height>16384) {
            width=1280;
            height=720;
        }
        const auto w=std::to_wstring(width),h=std::to_wstring(height);
        if(valve || source)result=valveDisplay({width,height},mode);
        else result=std::wstring(mode==ScreenMode::Fullscreen?L" -xres ":L" -win -xres ")+w+L" -yres "+h;
    }
    // Не разгоняем симуляцию SAGE. Для GoldSrc остаёмся в штатном диапазоне.
    if(valve && fps>0)
        result+=L" +fps_override 0 +fps_max "+std::to_wstring(std::clamp(fps,30,100));
    // Запуск теста остаётся локальным. Обычная кнопка не получает эти параметры.
    if(showcase) result+=id==70?L" +map c1a0":L" +maxplayers 1 +sv_lan 1 +map de_dust2";
    return result;
}

bool matchesInstallation(unsigned id,const fs::path& folder){
    const auto apps=installed();
    const auto normalized=folder.lexically_normal();
    return std::any_of(apps.begin(),apps.end(),[&](const Entry& e){
        return e.appId==id && !_wcsicmp(e.folder.c_str(),normalized.c_str());
    });
}

void launch(unsigned id,const fs::path& folder,bool windowFilter,int width,int height,int fps,bool showcase,bool studio,bool effects,ScreenMode mode) {
    if(!matchesInstallation(id,folder))
        throw winrt::hresult_error(E_FAIL,L"Steam game unavailable. Use Rescan Steam to locate the current installation.");
    // В эксклюзивном режиме GoldSrc WGC возвращает чёрный буфер.
    // Параметры передаются только клиенту Steam без изменения конфигурационных файлов.
    auto argsForGame=options(id,windowFilter,width,height,fps,showcase,mode);
    if(id==4500 && effects)argsForGame=L" "+rse::xray::lighting(folder,windowFilter);
    if(id==70 && studio)
        argsForGame=L" -game rse_runtime -insecure -gl +r_shadows 1"+argsForGame;
    if(!argsForGame.empty()) {
        auto exe=client()/L"steam.exe";
        auto args=L"-applaunch "+std::to_wstring(id)+argsForGame;
        if(reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr,L"open",exe.c_str(),args.c_str(),nullptr,SW_SHOWNORMAL))<=32)
            throw winrt::hresult_error(E_FAIL,L"Could not start Steam in windowed mode.");
        return;
    }
    auto address=L"steam://run/"+std::to_wstring(id);
    if(reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr,L"open",address.c_str(),nullptr,nullptr,SW_SHOWNORMAL))<=32)
        throw winrt::hresult_error(E_FAIL,L"Could not open Steam.");
}
}
