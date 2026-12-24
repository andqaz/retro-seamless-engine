/**
 * Подбор эффектов по доступным путям вывода RSE. Не запускает игры,
 * не обращается к XAML и не изменяет файлы конфигурации движков.
 */
#pragma once
#include "library.hpp"
#include "classic_quake.hpp"
#include "local_emperor.hpp"

namespace rse {
/// Игры с нативным перехватом текстур в модулях RSE.
inline bool textureAdapter(const Game& game) {
    return localEmperor(game) || classic::matches(game) || game.layer() || game.id==L"quake" || game.id==L"quake2";
}

/// Для фильтра готового кадра исходные текстуры недоступны.
inline bool supportsTextureOnly(const Game& game) {
    return !game.network.join && (textureAdapter(game) || game.studioAvailable() ||
        game.gogId==1739637082u || game.gogId==1947927225u);
}

/// Создаёт набор настроек для выбранного движка. Для двумерных игр
/// сохраняет границы спрайтов и не имитирует глубину сцены.
inline VisualSettings presetFor(const Game& game,Quality level) {
    if(level==Quality::Custom) return game.manual;
    VisualSettings settings;
    settings.windowFilter=!game.layer();
    settings.detail=settings.color=settings.edges=0;
    if(level==Quality::CleanMax) {
        auto result=presetFor(game,Quality::Maximum);
        result.cleanTextures=true;
        result.detail=result.surface=result.recovery=0;
        result.atmosphere=48;
        if(!result.light)result.atmosphere=0;
        return result;
    }
    if(level==Quality::Clean) {
        settings.cleanTextures=true;
        settings.enhance=true;
        settings.textureCNN=textureAdapter(game) && !game.network.join;
        settings.windowFilter=!game.layer() || game.screenMode!=ScreenMode::Fullscreen;
        settings.lumen2=game.studioAvailable() || game.screenMode!=ScreenMode::Fullscreen;
        settings.reconstruction=settings.lumen2?1:0;
        settings.color=16;
        settings.edges=24;
        settings.light=36;
        settings.glow=18;
        settings.atmosphere=32;
        settings.geometry=45;
        return settings;
    }
    if(level==Quality::Textures) {
        settings.cleanTextures=true;
        settings.enhance=supportsTextureOnly(game);
        settings.textureCNN=settings.enhance && textureAdapter(game);
        return settings;
    }
    if(game.id==L"generals" || game.id==L"zero") settings.effects=level!=Quality::Original && !game.network.join;
    if(level==Quality::Original) return settings;

    const bool maximum=level==Quality::Maximum;
    settings.lumen2=maximum && game.studioAvailable();
    const bool high=maximum || level==Quality::High;
    const bool sprites=game.id==L"cnc" || game.id==L"dune" ||
        game.steamId==2229850 || game.steamId==2229880;
    const bool engine=localEmperor(game) || game.shooter() || game.layer() || classic::matches(game);
    if(engine) {
        settings.smooth=true;
        settings.filter=maximum?4:high?3:2;
    }
    // Для SAGE переключатель Effects управляет камерой, не качеством графики.
    if(game.id==L"doom" || game.id==L"quake3" || game.steamId==4500 || game.steamId==280 || game.steamId==220) settings.effects=high;
    settings.enhance=true;
    settings.textureCNN=maximum && textureAdapter(game);
    settings.detail=sprites?12:high?12:8;
    settings.color=maximum?25:high?18:10;
    if(sprites) return settings;

    // Профиль Maximum использует пространственную сеть D3D11. В остальных
    // режимах Emperor сохраняет штатный внутренний путь вывода D3D9.
    if(game.id==L"generals" || game.id==L"zero" || (maximum && !sprites &&
       game.screenMode!=ScreenMode::Fullscreen))settings.windowFilter=true;
    if(maximum && settings.windowFilter && (game.screenMode!=ScreenMode::Fullscreen || game.id==L"quake" || classic::matches(game)))
        settings.lumen2=true;
    if(settings.windowFilter || game.id==L"quake3" || game.id==L"emperor") {
        if(maximum && settings.windowFilter)settings.reconstruction=1;
        settings.edges=high?30:15;
        settings.recovery=maximum?24:high?18:10;
        settings.light=maximum?36:high?27:16;
        settings.surface=maximum?14:high?10:4;
        settings.glow=maximum?40:high?22:0;
        settings.atmosphere=maximum?80:high?45:0;
        settings.geometry=maximum?58:high?36:12;
    }
    if(game.meshSupport() && !game.network.join) {
        settings.worldTextures=high;
        settings.hdTextures=maximum;
        settings.smoothModels=maximum;
    }
    return settings;
}

/// Пересчитывает именованный профиль при смене режима или версии движка.
/// Сохранённые ручные параметры и выбор моделей остаются без изменений.
inline void refreshPreset(Game& game) {
    if(game.quality!=Quality::Custom)
        static_cast<VisualSettings&>(game)=presetFor(game,game.quality);
}

/// Сохраняет ручной набор перед переключением и восстанавливает его по запросу.
inline void applyQuality(Game& game,Quality quality) {
    if(game.quality==Quality::Custom) game.manual=game;
    static_cast<VisualSettings&>(game)=presetFor(game,quality);
    if(game.modelPreset() && quality!=Quality::Custom)
        game.modelQuality=(quality==Quality::Maximum || quality==Quality::CleanMax)?4:quality==Quality::High?3:quality==Quality::Balanced?2:0;
    game.quality=quality;
}

/// Отмечает изменение отдельного эффекта, сохраняя его в ручном профиле.
inline void trackQuality(Game& game) {
    if(game.quality==Quality::Custom || presetFor(game,game.quality)!=static_cast<const VisualSettings&>(game)) {
        game.quality=Quality::Custom;
        game.manual=game;
    }
}
}
