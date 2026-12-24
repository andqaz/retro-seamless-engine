/**
 * Сканирует установки GOG Galaxy и автономных установщиков.
 * Передаёт локальному запуску RSE только существующие EXE внутри каталога игры.
 */
#define NOMINMAX
#include <windows.h>
#include "gog_library.hpp"
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <fstream>
#include <algorithm>
#include <map>

namespace rse::gog {
namespace fs=std::filesystem;
using namespace winrt;
namespace {
unsigned product(std::wstring_view text) {
    if(text.empty() || text.size()>10 || text.find_first_not_of(L"0123456789")!=text.npos)return 0;
    uint64_t value=0;
    for(auto c:text)value=value*10+c-L'0';
    return value<=UINT_MAX?unsigned(value):0;
}
fs::path executable(const fs::path& root,const fs::path& path) {
    std::error_code ec;
    if(path.empty() || _wcsicmp(path.extension().c_str(),L".exe") || path.native().starts_with(L"\\\\"))return {};
    auto base=fs::canonical(root,ec);
    if(ec)return {};
    auto target=fs::canonical(base/path,ec);
    if(ec || !fs::is_regular_file(target,ec))return {};
    auto prefix=base.wstring()+L"\\";
    return !_wcsnicmp(target.c_str(),prefix.c_str(),prefix.size())?target:fs::path{};
}
std::wstring value(HKEY key,const wchar_t* sub,const wchar_t* field) {
    wchar_t data[4096]{};
    DWORD size=sizeof(data);
    if(RegGetValueW(key,sub,field,RRF_RT_REG_SZ,nullptr,data,&size)!=ERROR_SUCCESS)return {};
    return data;
}
}
Entry manifest(const fs::path& file) {
    std::error_code ec;
    auto size=fs::file_size(file,ec);
    if(ec || !size || size>1024*1024)throw hresult_invalid_argument();
    std::string data(size,'\0');
    if(!std::ifstream(file,std::ios::binary).read(data.data(),size))throw hresult_invalid_argument();
    if(data.starts_with("\xef\xbb\xbf"))data.erase(0,3);
    auto doc=Windows::Data::Json::JsonObject::Parse(to_hstring(data));
    auto id=product(doc.GetNamedString(L"gameId",L""));
    auto title=doc.GetNamedString(L"name",L"");
    if(!id || title.empty() || title.size()>256 || title.size()!=wcslen(title.c_str()) ||
       file.filename()!=L"goggame-"+std::to_wstring(id)+L".info")throw hresult_invalid_argument();
    fs::path fallback;
    for(auto task:doc.GetNamedArray(L"playTasks")) {
        auto obj=task.GetObject();
        if(obj.GetNamedString(L"type",L"FileTask")!=L"FileTask")continue;
        auto path=executable(file.parent_path(),obj.GetNamedString(L"path",L"").c_str());
        if(path.empty())continue;
        if(obj.GetNamedBoolean(L"isPrimary",false))return {id,std::wstring(title),path};
        if(fallback.empty())fallback=path;
    }
    if(fallback.empty())throw hresult_invalid_argument(L"The executable is unavailable.");
    return {id,std::wstring(title),fallback};
}

std::vector<Entry> installed() {
    std::map<unsigned,Entry> games;
    auto scan=[&](const fs::path& file) {
        try {
            auto game=manifest(file);
            games.try_emplace(game.id,std::move(game));
        } catch(const hresult_error&) { OutputDebugStringW(L"RSE: skipped incomplete GOG manifest\n"); }
    };
    for(auto hive:{HKEY_LOCAL_MACHINE,HKEY_CURRENT_USER})for(auto view:{KEY_WOW64_32KEY,KEY_WOW64_64KEY}) {
        HKEY key{};
        if(RegOpenKeyExW(hive,L"SOFTWARE\\GOG.com\\Games",0,KEY_READ|view,&key)!=ERROR_SUCCESS)continue;
        struct Close { HKEY key; ~Close(){RegCloseKey(key);} } close{key};
        for(DWORD n=0;;++n) {
            wchar_t sub[256]{};
            DWORD len=256;
            if(RegEnumKeyExW(key,n,sub,&len,nullptr,nullptr,nullptr,nullptr)!=ERROR_SUCCESS)break;
            unsigned id=product(sub);
            fs::path root=value(key,sub,L"path");
            if(!id || !root.is_absolute() || root.native().starts_with(L"\\\\") || games.contains(id))continue;
            auto info=root/(L"goggame-"+std::to_wstring(id)+L".info");
            std::error_code ec;
            if(fs::is_regular_file(info,ec))scan(info);
            auto title=value(key,sub,L"gameName");
            auto exe=executable(root,value(key,sub,L"exe"));
            if(!exe.empty() && !title.empty())games.try_emplace(id,Entry{id,title,exe});
        }
    }
    for(auto folder:{L"C:\\GOG Games",L"C:\\Program Files (x86)\\GOG Galaxy\\Games"}) {
        std::error_code ec;
        for(fs::directory_iterator dir(folder,ec),end;!ec && dir!=end;dir.increment(ec)) {
            std::error_code error;
            for(fs::directory_iterator it(dir->path(),error);!error && it!=end;it.increment(error))
                if(it->path().extension()==L".info" && it->path().filename().native().starts_with(L"goggame-"))scan(it->path());
        }
    }
    std::vector<Entry> result;
    for(auto& [id,game]:games)result.push_back(std::move(game));
    std::sort(result.begin(),result.end(),[](auto& a,auto& b){return a.title<b.title;});
    return result;
}
}
