/**
 * Сериализация всей библиотеки RSE и проверка загружаемых профилей.
 * Восстановление собирает временную модель до изменения работающего окна.
 */
#define NOMINMAX
#include "library.hpp"
#include "profile_json.hpp"
#include "localization.hpp"
#include "visual_json.hpp"
#include "graphics_presets.hpp"
#include <cmath>

using namespace winrt;
using namespace Windows::Data::Json;
namespace {
constexpr int schema=1;
}

void GameLibrary::loadDocument(const std::string& bytes) {
    JsonObject json{nullptr};
    auto text=to_hstring(bytes);
    if(!text.empty() && text[0]==0xfeff) text=to_hstring(bytes.substr(3));
    if(!JsonObject::TryParse(text,json))
        throw hresult_invalid_argument(L"Invalid RSE profile document.");
    legacy=!json.HasKey(L"schemaVersion");
    if(!legacy && json.GetNamedNumber(L"schemaVersion",-1)!=schema)
        throw hresult_error(E_NOTIMPL,L"This profile format requires a different RSE version.");
    if(!json.HasKey(L"localGames") || json.GetNamedValue(L"localGames").ValueType()!=JsonValueType::Array)
        throw hresult_invalid_argument(L"Invalid game list.");
    if(!legacy) {
        for(const auto& game:games)
            if(!json.HasKey(game.id) || json.GetNamedValue(game.id).ValueType()!=JsonValueType::Object)
                throw hresult_invalid_argument(L"Incomplete game profiles.");
    }
    const auto choiceIndex=[&](const wchar_t* key) {
        const double value=json.GetNamedNumber(key,0.);
        return value==1 || value==2 ? int(value) : 0;
    };
    autoUpdate=json.GetNamedBoolean(L"autoUpdate",true);
    language=rse::i18n::codes[rse::i18n::index(json.GetNamedString(L"language",L"auto"))];
    const auto width=json.GetNamedNumber(L"paneWidth",248.);
    if(width>=minPane && width<=maxPane) paneWidth=int(width);
    const double order=json.GetNamedNumber(L"librarySort",0.);
    librarySort=order>=0 && order<=4 && std::floor(order)==order?unsigned(order):0;
    auto sources=[&](const wchar_t* key) {
        const double value=json.GetNamedNumber(key,7.);
        return value>=1 && value<=7 && std::floor(value)==value?unsigned(value):7u;
    };
    librarySources=sources(L"librarySources");
    importSources=sources(L"importSources");
    auto importOrder=json.GetNamedNumber(L"importSort",2.);
    importSort=importOrder>=2 && importOrder<=4 && std::floor(importOrder)==importOrder?unsigned(importOrder):2u;
    lastGame=json.GetNamedString(L"lastGame",L"").c_str();
    theme=choiceIndex(L"theme");
    windowMode=choiceIndex(L"windowMode");
    refreshRate=choiceIndex(L"refreshRate");
    comparisonMode=choiceIndex(L"comparisonMode");
    previewCache=choiceIndex(L"previewCache");
    showCovers=json.GetNamedBoolean(L"showCovers",true);
    if(auto entries=json.GetNamedArray(L"localGames",nullptr)) {
        for(auto value:entries) {
            if(value.ValueType()!=JsonValueType::Object) throw hresult_invalid_argument();
            auto entry=value.GetObject();
            auto pathText=entry.GetNamedString(L"path",L"");
            if(pathText.size()!=wcslen(pathText.c_str())) throw hresult_invalid_argument();
            {
                auto count=games.size();
                double app=entry.GetNamedNumber(L"steamId",0.);
                if(app<0 || app>UINT_MAX || std::floor(app)!=app) throw hresult_invalid_argument();
                auto index=addGame(pathText.c_str(),true,static_cast<unsigned>(app));
                if(index!=count) throw hresult_invalid_argument(L"Duplicate game entry.");
                const double gog=entry.GetNamedNumber(L"gogId",0.);
                if(gog<0 || gog>UINT_MAX || std::floor(gog)!=gog || (app && gog))throw hresult_invalid_argument();
                games[index].gogId=static_cast<unsigned>(gog);
                if(!app && entry.HasKey(L"galleryId")) {
                    std::wstring key(entry.GetNamedString(L"galleryId"));
                    if(key.empty() || key.size()>20 || key.find_first_not_of(L"0123456789")!=std::wstring::npos)
                        throw hresult_invalid_argument(L"Invalid gallery identifier.");
                    for(size_t i=0;i<index;++i)
                        if(games[i].galleryId==key) throw hresult_invalid_argument(L"Duplicate gallery.");
                    games[index].galleryId=key;
                }
                json.SetNamedValue(games[index].id,entry);
            }
        }
    }
    for(auto &g:games) {
        auto group=json.GetNamedObject(g.id,nullptr);
        if(!group) continue;
        if(g.external()) {
            auto title=group.GetNamedString(L"title",L"");
            if(!title.empty() && title.size()<=100) g.name=title;
        }
        auto artName=[&](const wchar_t* key) {
            std::wstring value(group.GetNamedString(key,L""));
            if(!value.empty() && (value.size()!=40 || (!value.ends_with(L".jpg") && !value.ends_with(L".png")) ||
                value.substr(0,36).find_first_not_of(L"0123456789abcdefABCDEF-")!=std::wstring::npos))
                throw hresult_invalid_argument(L"Invalid artwork name.");
            return value;
        };
        g.artStory=group.GetNamedString(L"artStory",L"");
        if(g.artStory.size()>640 || g.artStory.find(L'\0')!=g.artStory.npos)
            throw hresult_invalid_argument(L"Invalid artwork description.");
        g.coverFile=artName(L"coverFile");
        g.bannerFile=artName(L"bannerFile");
        auto fps=group.GetNamedNumber(L"fps",g.fps);
        if(fps>=10 && fps<=240) g.fps=int(fps);
        g.layout().modern=g.external()?group.GetNamedBoolean(L"wasdArrows",false):group.GetNamedBoolean(L"modernControls",true);
        auto speed=group.GetNamedNumber(L"mouseSpeed",100.);
        if(speed>=25 && speed<=250) g.layout().sensitivity=int(speed);
        if(!g.external()) {
            g.layouts[1].sensitivity=g.layout().sensitivity;
            rse::loadLayouts(g,group);
            if(group.HasKey(L"controlVersion") && group.HasKey(L"controls") &&
               group.GetNamedArray(L"controls").Size()!=g.layouts.size())
                throw hresult_invalid_argument(L"Invalid input profiles.");
        }
        g.officialModels=g.studioAvailable() && group.GetNamedBoolean(L"officialModels",false);
        g.optimize=group.GetNamedBoolean(L"optimize",true);
        g.trace=group.GetNamedBoolean(L"trace",true);
        auto choice=[&](const wchar_t* key,size_t count) {
            double value=group.GetNamedNumber(key,0.);
            return value>=0 && value<double(count) && int(value)==value?int(value):0;
        };
        if(!g.studioAvailable() && (g.external() || g.localModels()))g.modelQuality=choice(L"modelQuality",5);
        auto selection=[&](const wchar_t* key) {
            std::wstring value(group.GetNamedString(key,L""));
            return value.size()<=255?value:std::wstring{};
        };
        g.displayFormat=selection(L"displayFormat");
        g.comparisonPair=selection(L"comparisonPair");
        g.recordingName=selection(L"recordingName");
        g.fullPeriod=group.GetNamedBoolean(L"fullPeriod",false);
        const double position=group.GetNamedNumber(L"comparisonPosition",-1.);
        g.comparisonPosition=position>=0 && position<=100?int(position):-1;
        g.showFps=group.GetNamedBoolean(L"showFps",false);
        g.engineQuality=choice(L"engineQuality",5);
        g.resolution=choice(L"resolution",std::size(rse::resolutions));
        g.aspect=choice(L"aspect",std::size(rse::ratios));
        auto w=choice(L"displayWidth",16385),h=choice(L"displayHeight",16385);
        if(w>=640 && h>=480)g.displaySize={w,h};
        if(rse::controlsMode(g))g.screenMode=static_cast<rse::ScreenMode>(choice(L"screenMode",4));
        g.network.adapter=group.GetNamedString(L"adapter",L"");
        g.network.server=group.GetNamedString(L"server",L"");
        g.network.join=group.GetNamedBoolean(L"join",false);
        auto port=group.GetNamedNumber(L"udpPort",27960.);
        if(port>=1 && port<=65535 && int(port)==port) g.network.port=int(port);
        readVisuals(g,group,g);
        g.quality=static_cast<rse::Quality>(choice(L"visualPreset",8));
        if(!group.HasKey(L"visualPreset")) g.quality=rse::Quality::Custom;
        if(g.modelPreset() && !group.HasKey(L"modelQuality") && (g.quality==rse::Quality::Maximum || g.quality==rse::Quality::CleanMax))
            g.modelQuality=4;
        g.manual=g;
        if(auto manual=group.GetNamedObject(L"customVisuals",nullptr)) readVisuals(g.manual,manual,g);
        rse::refreshPreset(g);
        if(g.quality==rse::Quality::Custom) g.manual=g;
    }
}

std::string GameLibrary::document() const {
    JsonObject json;
    json.SetNamedValue(L"schemaVersion",JsonValue::CreateNumberValue(schema));
    json.SetNamedValue(L"paneWidth",JsonValue::CreateNumberValue(paneWidth));
    json.SetNamedValue(L"librarySort",JsonValue::CreateNumberValue(librarySort));
    json.SetNamedValue(L"librarySources",JsonValue::CreateNumberValue(librarySources));
    json.SetNamedValue(L"importSources",JsonValue::CreateNumberValue(importSources));
    json.SetNamedValue(L"importSort",JsonValue::CreateNumberValue(importSort));
    json.SetNamedValue(L"lastGame",JsonValue::CreateStringValue(lastGame));
    json.SetNamedValue(L"previewCache",JsonValue::CreateNumberValue(previewCache));
    json.SetNamedValue(L"autoUpdate",JsonValue::CreateBooleanValue(autoUpdate));
    json.SetNamedValue(L"language",JsonValue::CreateStringValue(language));
    json.SetNamedValue(L"theme",JsonValue::CreateNumberValue(theme));
    json.SetNamedValue(L"windowMode",JsonValue::CreateNumberValue(windowMode));
    json.SetNamedValue(L"refreshRate",JsonValue::CreateNumberValue(refreshRate));
    json.SetNamedValue(L"comparisonMode",JsonValue::CreateNumberValue(comparisonMode));
    json.SetNamedValue(L"showCovers",JsonValue::CreateBooleanValue(showCovers));
    JsonArray entries;
    for(auto &g:games) {
        JsonObject o;
        o.SetNamedValue(L"artStory",JsonValue::CreateStringValue(g.artStory));
        if(!g.coverFile.empty())o.SetNamedValue(L"coverFile",JsonValue::CreateStringValue(g.coverFile));
        if(!g.bannerFile.empty())o.SetNamedValue(L"bannerFile",JsonValue::CreateStringValue(g.bannerFile));
        if(g.external()) {
            if(g.gogId)o.SetNamedValue(L"gogId",JsonValue::CreateNumberValue(g.gogId));
            if(g.steamId) o.SetNamedValue(L"steamId",JsonValue::CreateNumberValue(g.steamId));
            if(!g.steamId) o.SetNamedValue(L"galleryId",JsonValue::CreateStringValue(g.galleryId));
            o.SetNamedValue(L"path",JsonValue::CreateStringValue(g.executable.wstring()));
            o.SetNamedValue(L"title",JsonValue::CreateStringValue(g.name));
        }
        if(g.external()) o.SetNamedValue(L"wasdArrows",JsonValue::CreateBooleanValue(g.layout().modern));
        o.SetNamedValue(L"modernControls",JsonValue::CreateBooleanValue(g.layout().modern));
        o.SetNamedValue(L"mouseSpeed",JsonValue::CreateNumberValue(g.layout().sensitivity));
        if(!g.external()) rse::saveLayouts(g,o);
        o.SetNamedValue(L"fps",JsonValue::CreateNumberValue(g.fps));
        o.SetNamedValue(L"optimize",JsonValue::CreateBooleanValue(g.optimize));
        o.SetNamedValue(L"trace",JsonValue::CreateBooleanValue(g.trace));
        o.SetNamedValue(L"displayFormat",JsonValue::CreateStringValue(g.displayFormat));
        o.SetNamedValue(L"comparisonPair",JsonValue::CreateStringValue(g.comparisonPair));
        o.SetNamedValue(L"comparisonPosition",JsonValue::CreateNumberValue(g.comparisonPosition));
        o.SetNamedValue(L"recordingName",JsonValue::CreateStringValue(g.recordingName));
        o.SetNamedValue(L"fullPeriod",JsonValue::CreateBooleanValue(g.fullPeriod));
        o.SetNamedValue(L"resolution",JsonValue::CreateNumberValue(g.resolution));
        o.SetNamedValue(L"aspect",JsonValue::CreateNumberValue(g.aspect));
        o.SetNamedValue(L"showFps",JsonValue::CreateBooleanValue(g.showFps));
        o.SetNamedValue(L"engineQuality",JsonValue::CreateNumberValue(g.engineQuality));
        o.SetNamedValue(L"displayWidth",JsonValue::CreateNumberValue(g.displaySize.width));
        o.SetNamedValue(L"displayHeight",JsonValue::CreateNumberValue(g.displaySize.height));
        o.SetNamedValue(L"screenMode",JsonValue::CreateNumberValue(int(g.screenMode)));
        if(g.external() || g.localModels())o.SetNamedValue(L"modelQuality",JsonValue::CreateNumberValue(g.modelQuality));
        if(g.studioAvailable())o.SetNamedValue(L"officialModels",JsonValue::CreateBooleanValue(g.officialModels));
        writeVisuals(g,o,g);
        o.SetNamedValue(L"visualPreset",JsonValue::CreateNumberValue(static_cast<int>(g.quality)));
        JsonObject manual;
        writeVisuals(g.quality==rse::Quality::Custom?static_cast<const rse::VisualSettings&>(g):g.manual,manual,g);
        o.SetNamedValue(L"customVisuals",manual);
        o.SetNamedValue(L"adapter",JsonValue::CreateStringValue(g.network.adapter));
        o.SetNamedValue(L"server",JsonValue::CreateStringValue(g.network.server));
        o.SetNamedValue(L"join",JsonValue::CreateBooleanValue(g.network.join));
        o.SetNamedValue(L"udpPort",JsonValue::CreateNumberValue(g.network.port));
        if(g.external()) entries.Append(o);
        else json.SetNamedValue(g.id,o);
    }
    json.SetNamedValue(L"localGames",entries);
    return to_string(json.Stringify());
}
