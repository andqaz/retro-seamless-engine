/**
 * Получает карточку GOG по идентификатору товара без доступа к аккаунту.
 * Сохраняет только текст и проверенные WIC изображения официального CDN.
 */
#define NOMINMAX
#include <windows.h>
#include "gog_art.hpp"
#include "steam_art.hpp"
#include "profile_archive.hpp"
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Data.Html.h>
#include <fstream>
#include <map>

namespace rse::gog {
namespace fs=std::filesystem;
using namespace winrt;
using Windows::Data::Json::JsonObject;
namespace {
JsonObject product(unsigned id,const std::wstring& language) {
    static const std::map<std::wstring,std::wstring> locales={
        {L"ru",L"ru-RU"},{L"de",L"de-DE"},{L"es",L"es-ES"},{L"fr",L"fr-FR"},
        {L"pt",L"pt-BR"},{L"zh",L"zh-CN"}};
    auto locale=locales.contains(language)?locales.at(language):L"en-US";
    auto bytes=art::get(L"api.gog.com",L"/v2/games/"+std::to_wstring(id)+L"?locale="+locale,2u<<20);
    return JsonObject::Parse(to_hstring(std::string(bytes.begin(),bytes.end())));
}
bool picture(const fs::path& path,const JsonObject& links,const wchar_t* key) {
    if(fs::is_regular_file(path) || !links.HasKey(key))return true;
    try {
        std::wstring url(links.GetNamedObject(key).GetNamedString(L"href"));
        constexpr std::wstring_view prefix=L"https://images.gog-statics.com";
        if(!url.starts_with(prefix))return false;
        url.erase(0,prefix.size());
        auto pos=url.find(L"{formatter}");
        if(pos!=url.npos)url.replace(pos,11,L"product_card_screenshot_748");
        if(url.empty() || url.front()!=L'/' || url.size()>256 || url.find(L"..")!=url.npos ||
           url.find_first_not_of(L"/abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-.")!=url.npos)return false;
        auto bytes=art::get(L"images.gog-statics.com",url,12u<<20);
        profiles::cacheImage(path,bytes);
        return true;
    } catch(const hresult_error&) {OutputDebugStringW(L"RSE: GOG artwork unavailable\n");return false;}
}
}
bool fetch(const fs::path& base,unsigned id,const std::wstring& language,bool pictures) {
    init_apartment();
    struct Apartment { ~Apartment(){uninit_apartment();} } apartment;
    auto dir=cache(base,id);
    auto story=dir/(language+L".txt");
    if(fs::is_regular_file(story) && (!pictures || (fs::is_regular_file(dir/L"cover.jpg") &&
        fs::is_regular_file(dir/L"banner.jpg") && fs::is_regular_file(dir/L"icon.png") &&
        fs::is_regular_file(dir/L"2.jpg"))))return true;
    auto doc=product(id,language);
    fs::create_directories(dir);
    if(!fs::is_regular_file(story)) {
        auto html=doc.GetNamedString(L"overview",L"");
        if(html.empty())html=doc.GetNamedString(L"description",L"");
        std::wstring text(Windows::Data::Html::HtmlUtilities::ConvertToText(html));
        for(auto& ch:text)if(iswspace(ch) || ch==160)ch=L' ';
        auto start=text.find_first_not_of(L' ');
        if(start!=text.npos) {
            text.erase(0,start);
            if(text.size()>350) {
                auto end=text.rfind(L' ',350);
                text.resize(end>180 && end<=350?end:350);
                if(IS_HIGH_SURROGATE(text.back()))text.pop_back();
                text+=L"…";
            }
            std::ofstream out(story,std::ios::binary);
            out<<to_string(text);
            if(!out)return false;
        }
    }
    if(!pictures)return true;
    auto links=doc.GetNamedObject(L"_links");
    bool ok=picture(dir/L"cover.jpg",links,L"boxArtImage");
    ok&=picture(dir/L"banner.jpg",links,L"backgroundImage");
    ok&=picture(dir/L"icon.png",links,L"icon");
    auto embedded=doc.GetNamedObject(L"_embedded");
    if(embedded.HasKey(L"screenshots")) {
        unsigned n=0;
        for(auto item:embedded.GetNamedArray(L"screenshots")) {
            ok&=picture(dir/(std::to_wstring(n)+L".jpg"),item.GetObject().GetNamedObject(L"_links"),L"self");
            if(++n==3)break;
        }
    }
    return ok;
}
}
