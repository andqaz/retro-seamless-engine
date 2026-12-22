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
namespace {
using Handle=std::unique_ptr<void,decltype(&WinHttpCloseHandle)>;
mesh::Bytes get(const wchar_t* host,const std::wstring& path,size_t limit) {
    using namespace winrt;
    Handle session(WinHttpOpen(L"RSE/1.0",WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,nullptr,nullptr,0),WinHttpCloseHandle);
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

Pictures download(unsigned id,bool cover,bool banner) {
    const auto path=L"/store_item_assets/steam/apps/"+std::to_wstring(id)+L"/";
    auto fetch=[&](const wchar_t* name) {
        auto bytes=get(L"shared.akamai.steamstatic.com",path+name,12<<20);
        if(bytes.size()<3 || bytes[0]!=255 || bytes[1]!=216)bytes.clear();
        return bytes;
    };
    Pictures result;
    if(cover)result.cover=fetch(L"library_600x900.jpg");
    if(banner) {
        result.banner=fetch(L"library_hero.jpg");
        if(result.banner.empty())result.banner=fetch(L"header.jpg");
    }
    return result;
}
}
