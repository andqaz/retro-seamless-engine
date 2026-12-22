/**
 * Формат настроек управления в settings.json. Загружает старые параметры
 * мыши без потерь. Имена команд и коды виртуальных клавиш из JSON не исполняются.
 */
#pragma once
#include "library.hpp"
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Data.Json.h>
#include <algorithm>
#include <set>

namespace rse {
namespace json=winrt::Windows::Data::Json;
/// Записывает профили одной игры в её раздел настроек.
inline void saveLayouts(const Game& game,const json::JsonObject& group) {
    json::JsonArray profiles;
    for(auto& p:game.layouts) {
        json::JsonObject item;
        item.SetNamedValue(L"name",json::JsonValue::CreateStringValue(p.name));
        item.SetNamedValue(L"enabled",json::JsonValue::CreateBooleanValue(p.modern));
        item.SetNamedValue(L"gamepad",json::JsonValue::CreateBooleanValue(p.controller));
        item.SetNamedValue(L"mouse",json::JsonValue::CreateNumberValue(p.sensitivity));
        item.SetNamedValue(L"look",json::JsonValue::CreateNumberValue(p.look));
        item.SetNamedValue(L"deadzone",json::JsonValue::CreateNumberValue(p.deadzone));
        json::JsonArray rows;
        for(auto& row:p.rows) {
            json::JsonObject entry;
            entry.SetNamedValue(L"key",json::JsonValue::CreateStringValue(row.key));
            entry.SetNamedValue(L"xbox",json::JsonValue::CreateNumberValue(row.pad[0]));
            entry.SetNamedValue(L"sony",json::JsonValue::CreateNumberValue(row.pad[1]));
            rows.Append(entry);
        }
        item.SetNamedValue(L"bindings",rows);
        profiles.Append(item);
    }
    group.SetNamedValue(L"controlVersion",json::JsonValue::CreateNumberValue(1));
    group.SetNamedValue(L"controls",profiles);
    group.SetNamedValue(L"activeControls",json::JsonValue::CreateStringValue(game.layout().name));
}

/// Проверяет границы значений и уникальность каждой колонки до замены профиля.
inline void loadLayouts(Game& game,const json::JsonObject& group) {
    auto list=group.GetNamedArray(L"controls",nullptr);
    if(!list) return;
    std::vector<Layout> loaded;
    const auto active=group.GetNamedString(L"activeControls",L"");
    for(unsigned i=0;i<std::min(32u,list.Size());++i) try {
        auto item=list.GetObjectAt(i);
        auto rows=item.GetNamedArray(L"bindings");
        auto profile=defaults(game.id);
        if(rows.Size()!=profile.rows.size()) continue;
        profile.modern=item.GetNamedBoolean(L"enabled",true);
        profile.controller=item.GetNamedBoolean(L"gamepad",false);
        auto bounded=[&](const wchar_t* key,int lo,int hi,int fallback){
            auto n=item.GetNamedNumber(key,fallback);
            return n>=lo && n<=hi ? int(n):fallback;
        };
        profile.sensitivity=bounded(L"mouse",25,250,100);
        profile.look=bounded(L"look",25,250,100);
        profile.deadzone=bounded(L"deadzone",5,40,18);
        std::set<std::wstring> used;
        std::set<int> buttons[2];
        bool valid=true;
        for(unsigned j=0;j<rows.Size() && valid;++j) {
            auto entry=rows.GetObjectAt(j);
            auto& row=profile.rows[j];
            auto allowed=keys(row);
            std::wstring key=entry.GetNamedString(L"key").c_str();
            if(std::find(allowed.begin(),allowed.end(),key)==allowed.end() || !used.insert(key).second) {
                valid=false;
                break;
            }
            row.key=key;
            for(int col=0;col<2;++col) {
                double n=entry.GetNamedNumber(col?L"sony":L"xbox");
                if(n<0 || n>=double(Count) || n!=int(n) || (n && !buttons[col].insert(int(n)).second)) { valid=false; break; }
                row.pad[col]=int(n);
            }
        }
        if(valid) addLayout(loaded,std::move(profile),item.GetNamedString(L"name").c_str());
    } catch(const winrt::hresult_error&) { OutputDebugStringW(L"RSE: ignored malformed control profile.\n"); }
    if(loaded.empty()) return;
    if(!group.HasKey(L"controlVersion") && loaded.size()==1) {
        auto pad=loaded.front();
        pad.controller=pad.modern=true;
        addLayout(loaded,std::move(pad),L"Gamepad");
    }
    game.layouts=std::move(loaded);
    game.current=0;
    for(size_t i=0;i<game.layouts.size();++i) if(game.layouts[i].name==active.c_str()) game.current=i;
}
}
