/**
 * Перенос настроек одной игры между библиотеками RSE.
 * Использует штатную проверку профилей, сохраняет местные пути, сеть и скриншоты.
 */
#define NOMINMAX
#include "library.hpp"
#include "profile_archive.hpp"
#include "steam_library.hpp"
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <algorithm>

using namespace winrt;
using namespace Windows::Data::Json;
namespace fs=std::filesystem;
namespace {
constexpr auto artRoot=L"user-data/compat/artwork";

JsonObject record(const JsonObject& library,const Game& game) {
    if(!game.external())return library.GetNamedObject(game.id);
    for(auto value:library.GetNamedArray(L"localGames")) {
        auto entry=value.GetObject();
        if(game.steamId?entry.GetNamedNumber(L"steamId",0.)==game.steamId:
           entry.GetNamedString(L"galleryId",L"")==game.galleryId)return entry;
    }
    throw hresult_invalid_argument();
}

bool privateKey(const hstring& key) {
    for(auto k:{L"path",L"galleryId",L"coverFile",L"bannerFile",L"adapter",L"server",L"join",L"udpPort",L"gogId",L"steamId"})
        if(key==k)return true;
    return false;
}
}

void GameLibrary::setArtwork(unsigned index,bool banner,const fs::path& file) {
    auto& game=games.at(index);
    if(game.steamId)throw hresult_invalid_argument();
    auto& name=banner?game.bannerFile:game.coverFile;
    std::wstring next;
    if(!file.empty()) {
        auto bytes=rse::profiles::image(file);
        next=rse::profiles::install(base/artRoot,bytes);
    }
    name.swap(next);
    try {save();}
    catch(...) {name.swap(next);throw;}
}

void GameLibrary::exportGame(unsigned index,const fs::path& file) const {
    const auto& game=games.at(index);
    auto row=record(JsonObject::Parse(to_hstring(document())),game);
    JsonObject settings,meta;
    for(auto field:row)if(!privateKey(field.Key()))settings.SetNamedValue(field.Key(),field.Value());
    meta.SetNamedValue(L"version",JsonValue::CreateNumberValue(1));
    meta.SetNamedValue(L"game",JsonValue::CreateStringValue(game.external()?
        (game.steamId?L"steam":L"local"):game.id));
    meta.SetNamedValue(L"steamId",JsonValue::CreateNumberValue(game.steamId));
    meta.SetNamedValue(L"settings",settings);
    rse::profiles::Archive package;
    package.json=to_string(meta.Stringify());
    for(bool banner:{false,true}) {
        auto path=artwork(index,banner);
        if(path.empty())continue;
        // Не передаём личные кадры, используемые как запасная миниатюра.
        if(path==comparisons(index)/L"Gameplay 01/before.png")continue;
        (banner?package.banner:package.cover)=rse::profiles::image(path);
    }
    package.save(file);
}

unsigned GameLibrary::importGame(const fs::path& file,const fs::path& exe) {
    if(running())throw hresult_invalid_argument(L"Close the game first.");
    auto package=rse::profiles::Archive::open(file);
    auto meta=JsonObject::Parse(to_hstring(package.json));
    if(meta.GetNamedNumber(L"version")!=1)throw hresult_invalid_argument();
    auto key=meta.GetNamedString(L"game");
    auto settings=meta.GetNamedObject(L"settings");
    auto id=meta.GetNamedNumber(L"steamId");
    if(!(id>=0 && id<=UINT_MAX) || id!=unsigned(id) || (key==L"steam")!=(id!=0))
        throw hresult_invalid_argument();
    GameLibrary staging(base,Defaults{});
    staging.games=games;
    unsigned index{};
    if(key==L"local") {
        if(exe.empty())throw hresult_invalid_argument();
        index=staging.addGame(exe);
    } else if(key==L"steam") {
        auto apps=rse::steam::installed();
        auto it=std::find_if(apps.begin(),apps.end(),[&](auto& app){return app.appId==id;});
        if(it==apps.end())throw hresult_invalid_argument(L"Steam installation not found.");
        index=staging.addGame(it->folder,false,it->appId);
        staging.games[index].executable=it->folder;
    } else {
        while(index<games.size() && games[index].id!=key)++index;
        if(index==games.size() || games[index].external() || !games[index].available)
            throw hresult_invalid_argument(L"Game not installed.");
    }
    auto json=JsonObject::Parse(to_hstring(staging.document()));
    auto row=record(json,staging.games[index]);
    for(auto field:settings) {
        if(privateKey(field.Key()) || !row.HasKey(field.Key()))throw hresult_invalid_argument();
        row.SetNamedValue(field.Key(),field.Value());
    }
    GameLibrary verified(base,Defaults{});
    verified.loadDocument(to_string(json.Stringify()));
    auto& game=verified.games.at(index);
    if(!package.cover.empty())game.coverFile=rse::profiles::install(base/artRoot,package.cover);
    if(!package.banner.empty())game.bannerFile=rse::profiles::install(base/artRoot,package.banner);
    staging.games[index]=std::move(game);
    games.swap(staging.games);
    try {save();}
    catch(...) {games.swap(staging.games);throw;}
    return index;
}
