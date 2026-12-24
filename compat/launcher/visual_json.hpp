/**
 * Чтение и запись параметров изображения для активного и ручного профилей.
 * Сохраняет совместимость с отдельными параметрами предыдущих версий RSE.
 */
#pragma once
#include "library.hpp"
#include <winrt/Windows.Data.Json.h>

namespace rse {
/// Проверяет диапазоны и доступность пакетов для конкретного движка.
inline void readVisuals(VisualSettings& g,const winrt::Windows::Data::Json::JsonObject& group,const Game& game) {
    const auto af=group.GetNamedNumber(L"filter",0.);
    g.filter=af>=0 && af<std::size(rse::filters) && int(af)==af?int(af):0;
    g.worldTextures=game.meshSupport() && group.GetNamedBoolean(L"worldTextures",false);
    g.smooth=group.GetNamedBoolean(L"smoothMips",false);
    g.hdTextures=game.meshSupport() && group.GetNamedBoolean(L"hdTextures",false);
    g.smoothModels=game.meshSupport() && group.GetNamedBoolean(L"smoothModels",false);
    g.effects=group.GetNamedBoolean(L"effects",false);
    g.windowFilter=!game.layer() || group.GetNamedBoolean(L"windowFilter",false);
    const auto method=group.GetNamedString(L"renderMethod",L"auto");
    g.lumen2=group.GetNamedBoolean(L"lumen2",
        group.GetNamedNumber(L"visualPreset",-1.)==static_cast<int>(Quality::Maximum));
    g.preferStudio=!game.studioAvailable() || method!=L"screen";
    if(game.layer() && (method==L"screen" || method==L"engine"))g.windowFilter=method==L"screen";
    g.cleanTextures=group.GetNamedBoolean(L"cleanTextures",false);
    g.textureCNN=group.GetNamedBoolean(L"textureCNN",false);
    g.enhance=group.GetNamedBoolean(L"enhance",false);
    auto percent=[&](const wchar_t* key,int fallback) {
        const auto value=group.GetNamedNumber(key,fallback);
        return value>=0 && value<=100 ? int(value):fallback;
    };
    g.detail=percent(L"detail",g.detail);
    g.color=percent(L"color",g.color);
    g.edges=percent(L"edges",g.edges);
    g.recovery=percent(L"recovery",0);
    g.light=percent(L"light",0);
    g.surface=percent(L"surface",0);
    g.glow=percent(L"glow",0);
    const double mode=group.GetNamedNumber(L"reconstruction",0.);
    g.reconstruction=mode==1 || mode==2 || mode==3 ? int(mode):0;
    if(!game.studioAvailable() && !g.windowFilter)g.lumen2=false;
    g.geometry=percent(L"geometry",0);
    g.atmosphere=percent(L"atmosphere",0);
    g.split=group.GetNamedBoolean(L"split",false);
}

/// Записывает только параметры изображения, сохраняя прочие поля объекта.
inline void writeVisuals(const VisualSettings& g,const winrt::Windows::Data::Json::JsonObject& o,const Game& game) {
    using winrt::Windows::Data::Json::JsonValue;
    o.SetNamedValue(L"filter",JsonValue::CreateNumberValue(g.filter));
    o.SetNamedValue(L"smoothMips",JsonValue::CreateBooleanValue(g.smooth));
    if(game.meshSupport()) o.SetNamedValue(L"hdTextures",JsonValue::CreateBooleanValue(g.hdTextures));
    if(game.meshSupport()) o.SetNamedValue(L"smoothModels",JsonValue::CreateBooleanValue(g.smoothModels));
    if(game.meshSupport()) o.SetNamedValue(L"worldTextures",JsonValue::CreateBooleanValue(g.worldTextures));
    o.SetNamedValue(L"effects",JsonValue::CreateBooleanValue(g.effects));
    o.SetNamedValue(L"cleanTextures",JsonValue::CreateBooleanValue(g.cleanTextures));
    o.SetNamedValue(L"textureCNN",JsonValue::CreateBooleanValue(g.textureCNN));
    o.SetNamedValue(L"lumen2",JsonValue::CreateBooleanValue(g.lumen2));
    const auto method=game.studioAvailable() && g.preferStudio?L"studio-gl":g.windowFilter?L"screen":L"engine";
    o.SetNamedValue(L"renderMethod",JsonValue::CreateStringValue(method));
    o.SetNamedValue(L"windowFilter",JsonValue::CreateBooleanValue(g.windowFilter));
    o.SetNamedValue(L"enhance",JsonValue::CreateBooleanValue(g.enhance));
    o.SetNamedValue(L"detail",JsonValue::CreateNumberValue(g.detail));
    o.SetNamedValue(L"color",JsonValue::CreateNumberValue(g.color));
    o.SetNamedValue(L"edges",JsonValue::CreateNumberValue(g.edges));
    o.SetNamedValue(L"recovery",JsonValue::CreateNumberValue(g.recovery));
    o.SetNamedValue(L"surface",JsonValue::CreateNumberValue(g.surface));
    o.SetNamedValue(L"glow",JsonValue::CreateNumberValue(g.glow));
    o.SetNamedValue(L"reconstruction",JsonValue::CreateNumberValue(g.reconstruction));
    o.SetNamedValue(L"geometry",JsonValue::CreateNumberValue(g.geometry));
    o.SetNamedValue(L"atmosphere",JsonValue::CreateNumberValue(g.atmosphere));
    o.SetNamedValue(L"light",JsonValue::CreateNumberValue(g.light));
    o.SetNamedValue(L"split",JsonValue::CreateBooleanValue(g.split));
}
}
