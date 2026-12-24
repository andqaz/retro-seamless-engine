/**
 * Поиск карточек Steam, GOG и англоязычной Wikipedia для локальных игр.
 * Сетевые ответы ограничены по размеру. Ссылки на изображения принимаются
 * только с разрешённых CDN. Выбор карточки не меняет идентификатор игры.
 */
#define NOMINMAX
#include <windows.h>
#include "catalog_art.hpp"
#include "gog_art.hpp"
#include "profile_archive.hpp"
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Foundation.h>
#include <fstream>
#include <algorithm>

namespace rse::art {
using namespace winrt;
using Windows::Data::Json::JsonObject;
namespace fs=std::filesystem;
namespace {
JsonObject request(const wchar_t* host,const std::wstring& path) {
    auto bytes=get(host,path,2u<<20);
    return JsonObject::Parse(to_hstring(std::string(bytes.begin(),bytes.end())));
}
std::wstring escaped(const std::wstring& title) {
    return std::wstring(Windows::Foundation::Uri::EscapeComponent(title));
}
JsonObject article(std::wstring title) {
    std::replace(title.begin(),title.end(),L' ',L'_');
    return request(L"en.wikipedia.org",L"/api/rest_v1/page/summary/"+escaped(title));
}
void addGog(std::vector<Match>& rows,const std::wstring& title) {
    auto doc=request(L"catalog.gog.com",L"/v1/catalog?limit=12&countryCode=US&locale=en-US&currencyCode=USD&query="+escaped(title));
    for(auto entry:doc.GetNamedArray(L"products")) {
        auto obj=entry.GetObject();
        std::wstring name(obj.GetNamedString(L"title",L"")),id(obj.GetNamedString(L"id",L""));
        if(name.empty() || name.size()>200 || id.empty() || id.size()>10 ||
           id.find_first_not_of(L"0123456789")!=id.npos)continue;
        auto number=std::stoull(id);
        if(number && number<=UINT_MAX)rows.push_back({unsigned(number),name,Catalog::Gog});
        if(rows.size()>=24)break;
    }
}
Pictures wikiCover(const std::wstring& name) {
    auto doc=article(name);
    std::wstring url(doc.GetNamedObject(L"originalimage").GetNamedString(L"source"));
    constexpr std::wstring_view host=L"https://upload.wikimedia.org";
    if(!url.starts_with(L"https://upload.wikimedia.org/wikipedia/"))return {};
    url.erase(0,host.size());
    if(auto pos=url.find_first_of(L"?#");pos!=url.npos)url.resize(pos);
    if(url.size()>512 || url.find(L"..")!=url.npos || url.find_first_of(L"\r\n\\")!=url.npos)return {};
    Pictures result;
    result.cover=get(L"upload.wikimedia.org",url,12u<<20);
    std::wstring text(doc.GetNamedString(L"extract",L""));
    auto end=text.find(L". ");
    if(end<360)text.resize(end+1);
    if(!text.empty() && text.size()<400 && name.size()<=150) {
        auto slug=name;
        std::replace(slug.begin(),slug.end(),L' ',L'_');
        result.story=text+L" (https://en.wikipedia.org/wiki/"+slug+L" · CC BY-SA 4.0)";
    }
    return result;
}
}
const wchar_t* catalogName(Catalog source) {
    return source==Catalog::Steam?L"Steam":source==Catalog::Gog?L"GOG":L"Wikipedia";
}
std::vector<Match> searchCatalogs(const std::wstring& title) {
    if(title.empty() || title.size()>100)return {};
    std::vector<Match> rows;
    unsigned failures=0;
    try { rows=search(title); }
    catch(const hresult_error&) { ++failures; }
    try { addGog(rows,title); }
    catch(const hresult_error&) { ++failures; }
    try {
        auto page=article(title);
        std::wstring info(page.GetNamedString(L"description",L""));
        if(page.HasKey(L"originalimage") && info.find(L"game")!=info.npos)
            rows.push_back({0,std::wstring(page.GetNamedString(L"title")),Catalog::Wikipedia});
    } catch(const hresult_error&) { ++failures; }
    if(failures==3 && rows.empty())throw hresult_error(E_FAIL);
    std::stable_partition(rows.begin(),rows.end(),[&](const Match& row){return !_wcsicmp(title.c_str(),row.title.c_str());});
    return rows;
}
Pictures catalogPictures(const Match& item,const fs::path& base,const std::wstring& language) {
    if(item.source==Catalog::Wikipedia)return wikiCover(item.title);
    if(item.source==Catalog::Steam) {
        auto result=download(item.id);
        try { result.story=description(item.id,language); }
        catch(const hresult_error&) { OutputDebugStringW(L"RSE: Steam description unavailable.\n"); }
        if(result.story.size()>640)result.story.clear();
        return result;
    }
    gog::fetch(base,item.id,language,true);
    auto dir=gog::cache(base,item.id);
    Pictures result;
    if(fs::exists(dir/L"cover.jpg"))result.cover=profiles::image(dir/L"cover.jpg");
    for(auto name:{L"banner.jpg",L"0.jpg"})if(fs::exists(dir/name)){
        result.banner=profiles::image(dir/name);
        break;
    }
    std::ifstream input(dir/(language+L".txt"),std::ios::binary);
    std::string text;
    if(std::getline(input,text) && text.size()<=2560)result.story=to_hstring(text);
    if(result.story.size()>640)result.story.clear();
    return result;
}
}
