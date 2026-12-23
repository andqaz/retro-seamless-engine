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
    Game layered(L"emperor",L"Emperor",L"D3D",L"");
    roundTrip(layered,L"engine");
    layered.windowFilter=true;
    roundTrip(layered,L"screen");
    std::cout<<"Visual profiles OK\n";
}
