/**
 * Подбор эффектов по доступным путям вывода RSE. Не запускает игры,
 * не обращается к XAML и не изменяет файлы конфигурации движков.
 */
#pragma once
#include "library.hpp"

namespace rse {
/// Создаёт набор настроек для выбранного движка. Для двумерных игр
/// сохраняет границы спрайтов и не имитирует глубину сцены.
inline VisualSettings presetFor(const Game& game,Quality level) {
    if(level==Quality::Custom) return game.manual;
    VisualSettings settings;
    settings.windowFilter=!game.layer();
    settings.detail=settings.color=settings.edges=0;
    if(game.id==L"generals" || game.id==L"zero") settings.effects=level!=Quality::Original && !game.network.join;
    if(level==Quality::Original) return settings;

    const bool maximum=level==Quality::Maximum;
    settings.lumen2=maximum && game.studioAvailable();
    const bool high=maximum || level==Quality::High;
    const bool sprites=game.id==L"cnc" || game.id==L"dune" ||
        game.steamId==2229850 || game.steamId==2229880;
    const bool engine=game.shooter() || game.layer();
    if(engine) {
        settings.smooth=true;
        settings.filter=maximum?4:high?3:2;
    }
    // Для SAGE переключатель Effects управляет камерой, не качеством графики.
    if(game.id==L"doom" || game.id==L"quake3" || game.steamId==4500 || game.steamId==280 || game.steamId==220) settings.effects=high;
    settings.enhance=true;
    settings.detail=sprites?12:high?12:8;
    settings.color=maximum?25:high?18:10;
    if(sprites) return settings;

    // Профиль Maximum использует пространственную сеть D3D11. В остальных
    // режимах Emperor сохраняет штатный внутренний путь вывода D3D9.
    if(game.id==L"generals" || game.id==L"zero" || (maximum && game.id==L"emperor" &&
       game.screenMode!=ScreenMode::Fullscreen))settings.windowFilter=true;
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

/// Сохраняет ручной набор перед переключением и восстанавливает его по запросу.
inline void applyQuality(Game& game,Quality quality) {
    if(game.quality==Quality::Custom) game.manual=game;
    static_cast<VisualSettings&>(game)=presetFor(game,quality);
    if(game.modelPreset() && quality!=Quality::Custom)
        game.modelQuality=quality==Quality::Maximum?4:quality==Quality::High?3:quality==Quality::Balanced?2:0;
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
