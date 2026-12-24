/**
 * HTTPS-клиент для публичного поиска Steam и иллюстраций библиотеки.
 * Разрешены фиксированные узлы, ограниченный ответ и запросы без cookies.
 */
#define NOMINMAX
#include "steam_art.hpp"
#include <windows.h>
#include <winhttp.h>
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Foundation.h>
#include <memory>
#include <algorithm>
#pragma comment(lib,"winhttp.lib")

namespace rse::art {
using Handle=std::unique_ptr<void,decltype(&WinHttpCloseHandle)>;
mesh::Bytes get(const wchar_t* host,const std::wstring& path,size_t limit) {
    using namespace winrt;
    Handle session(WinHttpOpen(L"RSE/1.0 (https://github.com/andqaz/retro-seamless-engine)",WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,nullptr,nullptr,0),WinHttpCloseHandle);
    check_bool(session && WinHttpSetTimeouts(session.get(),5000,6000,6000,10000));
    Handle server(WinHttpConnect(session.get(),host,INTERNET_DEFAULT_HTTPS_PORT,0),WinHttpCloseHandle);
    if(!server)throw_last_error();
    Handle request(WinHttpOpenRequest(server.get(),L"GET",path.c_str(),nullptr,nullptr,nullptr,
        WINHTTP_FLAG_SECURE|WINHTTP_FLAG_ESCAPE_DISABLE),WinHttpCloseHandle);
    DWORD flags=WINHTTP_DISABLE_COOKIES|WINHTTP_DISABLE_REDIRECTS;
    check_bool(request && WinHttpSetOption(request.get(),WINHTTP_OPTION_DISABLE_FEATURE,&flags,sizeof(flags)));
    check_bool(WinHttpSendRequest(request.get(),nullptr,0,nullptr,0,0,0));
    check_bool(WinHttpReceiveResponse(request.get(),nullptr));
    DWORD status{},size=sizeof(status);
    check_bool(WinHttpQueryHeaders(request.get(),WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,nullptr,&status,&size,nullptr));
    if(status!=200)return {};
    mesh::Bytes bytes;
    unsigned char block[32768];
    for(;;) {
        DWORD n{};
        check_bool(WinHttpReadData(request.get(),block,sizeof(block),&n));
        if(!n)return bytes;
        if(bytes.size()+n>limit)throw hresult_invalid_argument();
        bytes.insert(bytes.end(),block,block+n);
    }
}

std::vector<Match> search(const std::wstring& title) {
    using namespace winrt;
    if(title.empty() || title.size()>100)return {};
    auto term=Windows::Foundation::Uri::EscapeComponent(title);
    auto bytes=get(L"store.steampowered.com",L"/api/storesearch/?l=english&cc=us&term="+std::wstring(term),1<<20);
    if(bytes.empty())throw hresult_error(E_FAIL);
    auto doc=Windows::Data::Json::JsonObject::Parse(to_hstring(std::string(bytes.begin(),bytes.end())));
    std::vector<Match> rows;
    for(auto entry:doc.GetNamedArray(L"items")) {
        auto item=entry.GetObject();
        double id=item.GetNamedNumber(L"id",0.);
        auto name=item.GetNamedString(L"name",L"");
        if(id>0 && id<=UINT_MAX && unsigned(id)==id && !name.empty() && name.size()<=200 &&
           item.GetNamedString(L"type",L"app")==L"app")
            rows.push_back({unsigned(id),std::wstring(name)});
        if(rows.size()==12)break;
    }
    std::stable_partition(rows.begin(),rows.end(),[&](auto& row){return !_wcsicmp(title.c_str(),row.title.c_str());});
    return rows;
}

std::wstring description(unsigned id,const std::wstring& code) {
    using namespace winrt;
    const auto language=code==L"ru"?L"russian":code==L"zh"?L"schinese":code==L"de"?L"german":
        code==L"fr"?L"french":code==L"es"?L"spanish":code==L"pt"?L"brazilian":L"english";
    const auto key=std::to_wstring(id);
    auto bytes=get(L"store.steampowered.com",L"/api/appdetails?appids="+key+L"&filters=basic&l="+language,2<<20);
    if(bytes.empty()) return {};
    auto doc=Windows::Data::Json::JsonObject::Parse(to_hstring(std::string(bytes.begin(),bytes.end())));
    auto app=doc.GetNamedObject(key);
    if(!app.GetNamedBoolean(L"success",false)) return {};
    std::wstring text(app.GetNamedObject(L"data").GetNamedString(L"short_description",L""));
    if(text.size()>1024 || text.find_first_not_of(L" \r\n\t")==std::wstring::npos) return {};
    return text;
}

namespace {
bool isHash(std::wstring_view text) {
    return text.size()==40 && text.find_first_not_of(L"0123456789abcdefABCDEF")==text.npos;
}

// Из ответа Steam берём только хеши и фиксированные имена, никогда произвольный URL.
winrt::Windows::Data::Json::JsonObject catalog(const std::wstring& id) {
    using namespace winrt;
    using namespace Windows::Data::Json;
    const auto request=LR"({"ids":[{"appid":)"+id+
        LR"(}],"context":{"language":"english","country_code":"US"},"data_request":{"include_assets":true}})";
    auto term=Windows::Foundation::Uri::EscapeComponent(request);
    auto data=get(L"api.steampowered.com",L"/IStoreBrowseService/GetItems/v1/?input_json="+std::wstring(term),1<<20);
    if(data.empty())return {};
    auto response=JsonObject::Parse(to_hstring(std::string(data.begin(),data.end()))).GetNamedObject(L"response");
    auto items=response.GetNamedArray(L"store_items");
    if(items.Size()!=1)return {};
    auto item=items.GetObjectAt(0);
    if(item.GetNamedNumber(L"appid",0)!=std::stoul(id))return {};
    return item.GetNamedObject(L"assets");
}

mesh::Bytes jpeg(const wchar_t* host,const std::wstring& path) {
    try {
        auto bytes=get(host,path,12<<20);
        if(bytes.size()>3 && bytes[0]==255 && bytes[1]==216)return bytes;
    } catch(const winrt::hresult_error&) {
        OutputDebugStringW(L"Steam artwork request failed.\n");
    }
    return {};
}
}

Pictures download(unsigned id,bool cover,bool banner,bool icon) {
    using namespace winrt;
    Pictures result;
    if(!id || !(cover || banner || icon))return result;
    const auto key=std::to_wstring(id);
    const auto path=L"/store_item_assets/steam/apps/"+key+L"/";
    Windows::Data::Json::JsonObject assets;
    try {assets=catalog(key);}
    catch(const hresult_error&) {OutputDebugStringW(L"Steam artwork catalog unavailable. Trying legacy paths.\n");}
    auto fetch=[&](const wchar_t* field,const wchar_t* file) {
        const std::wstring name(assets.GetNamedString(field,L""));
        constexpr auto host=L"shared.akamai.steamstatic.com";
        if(name.size()>41 && isHash(name.substr(0,40)) && name[40]==L'/' && name.substr(41)==file) {
            auto bytes=jpeg(host,path+name);
            if(!bytes.empty())return bytes;
        }
        return jpeg(host,path+file);
    };
    if(cover) {
        result.cover=fetch(L"library_capsule",L"library_600x900.jpg");
        if(result.cover.empty())result.cover=fetch(L"header",L"header.jpg");
    }
    if(banner) {
        result.banner=fetch(L"library_hero",L"library_hero.jpg");
        if(result.banner.empty())result.banner=fetch(L"header",L"header.jpg");
    }
    if(icon) {
        const std::wstring hash(assets.GetNamedString(L"community_icon",L""));
        if(isHash(hash))result.icon=jpeg(L"cdn.akamai.steamstatic.com",L"/steamcommunity/public/images/apps/"+key+L"/"+hash+L".jpg");
    }
    return result;
}
}
