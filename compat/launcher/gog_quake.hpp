/**
 * Оконные параметры пяти штатных выпусков Quake из GOG.
 * Лаунчер сохраняет путь установки GOG для всех профилей графики.
 */
#pragma once
#include "library.hpp"

namespace rse::gog {
/// Настраивает размер окна KEX и штатный загрузчик классической Quake II.
inline std::wstring quakeOptions(const Game& game,bool showcase) {
    std::wstring args;
    auto [width,height]=game.viewport();
    if(game.gogId==1739637082u || game.gogId==1947927225u) {
        if(game.captureFrames()) {
            args=game.gogId==1739637082u?L"+v_windowed 1 +v_borderless 0":L"+v_windowmode 0";
            args+=L" +v_width "+std::to_wstring(width)+L" +v_height "+std::to_wstring(height);
        }
        if(showcase)args+=game.gogId==1739637082u?L" +map start":L" +map base1";
    }
    if(game.gogId==1435828198u && game.captureFrames()) {
        args=L"-window -width "+std::to_wstring(width)+L" -height "+std::to_wstring(height);
        if(showcase)args+=L" +map start";
    }
    if(game.gogId==1441704824u && !_wcsicmp(game.executable.filename().c_str(),L"Q2Launcher.exe"))
        args=L"1441704824 Q2Launcher.ini";
    if(game.gogId==1441704920u && game.captureFrames()) {
        args=L"+set r_fullscreen 0 +set r_mode -1 +set r_customwidth "+std::to_wstring(width)+
             L" +set r_customheight "+std::to_wstring(height);
        if(showcase)args+=L" +set com_introplayed 1 +set cg_fov 106 +map q3dm1";
    }
    return args;
}
}
