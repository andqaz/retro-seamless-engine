/**
 * Проверяет выбор метода визуального профиля и запуск GoldSrc без пакетов.
 * Использует настоящий JSON WinRT и план лаунчера, не требует установки Steam.
 */
#define NOMINMAX
#include "../launcher/visual_json.hpp"
#include "../launcher/geometry_job.hpp"
#include "../launcher/graphics_presets.hpp"
#include <cassert>
#include <iostream>

using winrt::Windows::Data::Json::JsonObject;

/// Проверяет повторное чтение всех параметров активного и ручного профиля.
static void roundTrip(const Game& game,const wchar_t* expected) {
    JsonObject record;
    rse::writeVisuals(game,record,game);
    assert(record.GetNamedString(L"renderMethod")==expected);
    rse::VisualSettings copy;
    rse::readVisuals(copy,JsonObject::Parse(record.Stringify()),game);
    assert(copy==static_cast<const rse::VisualSettings&>(game));
}

int main() {
    winrt::init_apartment();
    // Steam хранит каталог, GOG — EXE. Переиздание не должно подменяться.
    Game quake(L"local-1",L"Quake",L"OpenGL",L"");
    quake.steamId=2310;
    quake.executable=L"C:/Steam/Quake";
    rse::applyQuality(quake,rse::Quality::Maximum);
    assert(quake.textureCNN && quake.lumen2 && quake.light && quake.geometry);
    quake.steamId=0;
    quake.executable=L"C:/Games/Quake/Glquake.exe";
    quake.gogId=1435828198;
    quake.screenMode=rse::ScreenMode::Fullscreen;
    rse::applyQuality(quake,rse::Quality::CleanMax);
    assert(quake.textureCNN && quake.lumen2 && quake.cleanTextures);
    quake.gogId=1739637082;
    assert(!rse::classic::matches(quake));
    Game game(L"local",L"Half-Life",L"OpenGL",L"");
    game.steamId=70;
    game.executable=L"C:/Steam/Half-Life";
    game.modelQuality=4;
    rse::readVisuals(game,JsonObject::Parse(LR"({"enhance":true,"light":36,"atmosphere":80})"),game);
    assert(game.light==36 && game.atmosphere==80 && !game.lumen2);
    rse::VisualSettings migrated;
    rse::readVisuals(migrated,JsonObject::Parse(LR"({"visualPreset":3})"),game);
    assert(migrated.lumen2);
    rse::readVisuals(migrated,JsonObject::Parse(LR"({"visualPreset":2})"),game);
    assert(!migrated.lumen2);
    roundTrip(game,L"studio-gl");
    for(auto quality:{rse::Quality::Balanced,rse::Quality::High,rse::Quality::Maximum}) {
        rse::applyQuality(game,quality);
        assert(game.lumen2==(quality==rse::Quality::Maximum));
        auto job=rse::geometry::plan(game,{});
        assert(!rse::geometry::supportsFiles(game) && job.gold && !job.level);
        assert(job.dest==game.executable/L"rse_runtime");
        roundTrip(game,L"studio-gl");
    }
    game.lumen2=false;
    rse::trackQuality(game);
    assert(game.quality==rse::Quality::Custom && !game.manual.lumen2);
    rse::applyQuality(game,rse::Quality::Maximum);
    rse::applyQuality(game,rse::Quality::Custom);
    assert(!game.lumen2);
    roundTrip(game,L"studio-gl");
    game.preferStudio=false;
    roundTrip(game,L"screen");
    assert(rse::geometry::plan(game,{}).dest.empty());
    rse::applyQuality(game,rse::Quality::Original);
    assert(rse::geometry::plan(game,{}).dest.empty());
    game.steamId=10;
    game.enhance=true;
    assert(!rse::geometry::plan(game,{}).gold);
    roundTrip(game,L"screen");
    for(auto id:{L"generals",L"zero",L"emperor",L"quake3"}) {
        Game adapter(id,id,L"",L"");
        adapter.quality=rse::Quality::Custom;
        adapter.geometry=7;
        rse::applyQuality(adapter,rse::Quality::Maximum);
        adapter.geometry=0;
        adapter.textureCNN=false;
        rse::refreshPreset(adapter);
        assert(adapter.geometry==58 && adapter.light && adapter.lumen2);
        assert(adapter.captureFrames() && adapter.textureCNN && adapter.reconstruction==1);
        roundTrip(adapter,L"screen");
        adapter.screenMode=rse::ScreenMode::Fullscreen;
        rse::refreshPreset(adapter);
        assert(!adapter.captureFrames());
        adapter.screenMode=rse::ScreenMode::Windowed;
        rse::refreshPreset(adapter);
        assert(adapter.lumen2 && adapter.captureFrames());
        rse::applyQuality(adapter,rse::Quality::Custom);
        rse::refreshPreset(adapter);
        assert(adapter.geometry==7 && !adapter.textureCNN);
    }
    Game arena(L"quake3",L"Quake III",L"OpenGL",L"");
    rse::applyQuality(arena,rse::Quality::Maximum);
    assert(arena.windowFilter && arena.lumen2 && arena.reconstruction==1);
    roundTrip(arena,L"screen");
    arena.screenMode=rse::ScreenMode::Fullscreen;
    rse::applyQuality(arena,rse::Quality::Maximum);
    assert(!arena.lumen2);
    Game layered(L"emperor",L"Emperor",L"D3D",L"");
    roundTrip(layered,L"engine");
    rse::applyQuality(layered,rse::Quality::Maximum);
    assert(layered.windowFilter && layered.lumen2 && layered.reconstruction==1);
    roundTrip(layered,L"screen");
    rse::applyQuality(layered,rse::Quality::High);
    assert(!layered.lumen2);
    layered.windowFilter=true;
    roundTrip(layered,L"screen");
    for(auto id:{L"generals",L"zero",L"emperor",L"quake",L"quake2",L"quake3"}) {
        Game test(id,id,L"",L"");
        rse::applyQuality(test,rse::Quality::Maximum);
        rse::applyQuality(test,rse::Quality::Textures);
        assert(test.enhance && test.textureCNN && !test.captureFrames() && !test.modelQuality);
        assert(!test.detail && !test.color && !test.edges && !test.light && !test.reconstruction);
        assert(!test.surface && !test.atmosphere && !test.glow && !test.geometry && !test.lumen2);
        rse::applyQuality(test,rse::Quality::Clean);
        assert(test.textureCNN && test.captureFrames() && test.light && test.geometry && test.lumen2);
        assert(!test.detail && !test.surface && !test.recovery && test.glow && test.edges);
        roundTrip(test,L"screen");
        rse::applyQuality(test,rse::Quality::CleanMax);
        assert(test.cleanTextures && test.textureCNN && !test.detail && !test.surface && !test.recovery);
        assert(test.light && test.geometry && test.lumen2);
        roundTrip(test,L"screen");
        test.color=17;
        rse::trackQuality(test);
        rse::applyQuality(test,rse::Quality::Maximum);
        assert(!test.cleanTextures);
        rse::applyQuality(test,rse::Quality::Custom);
        assert(test.cleanTextures && test.color==17);
    }
    std::cout<<"Visual profiles OK\n";
}
