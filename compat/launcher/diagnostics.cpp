/**
 * Локальный отчёт выбранного профиля. Разделяет настройки следующего запуска,
 * фактический захват текущего окна и историю Present. Не экспортирует пути,
 * адреса серверов, имена игр пользователя, снимки или содержимое конфигов.
 */
#define NOMINMAX
#include "library.hpp"
#include "frame_inputs.hpp"
#include "preparation.hpp"
#include <winrt/base.h>
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <fstream>

namespace fs=std::filesystem;
using namespace winrt;
using namespace Windows::Data::Json;

fs::path GameLibrary::diagnostics(unsigned index) const {
    const auto& game=games.at(index);
    const bool live=active==int(index);
    JsonObject report;
    report.SetNamedValue(L"format",JsonValue::CreateStringValue(L"RSE diagnostics 1"));
    report.SetNamedValue(L"profile",JsonValue::CreateStringValue(game.steamId?L"Steam":game.external()?L"Local":game.id));
    report.SetNamedValue(L"filesPresent",JsonValue::CreateBooleanValue(installed(index)));
    report.SetNamedValue(L"enhanceRequested",JsonValue::CreateBooleanValue(game.enhance));
    report.SetNamedValue(L"windowFilterRequested",JsonValue::CreateBooleanValue(game.enhance && game.windowFilter));
    report.SetNamedValue(L"configuredLimit",JsonValue::CreateNumberValue(game.fps));
    report.SetNamedValue(L"controllerRequested",JsonValue::CreateBooleanValue(game.layout().controller));
    auto missing=rse::missingPacks(base/L"user-data/compat"/game.id,game.id,game.smoothModels,game.hdTextures,game.worldTextures);
    report.SetNamedValue(L"missingOptionalPacks",JsonValue::CreateStringValue(missing));
    report.SetNamedValue(L"session",JsonValue::CreateStringValue(live?sessionMode:L"Inactive"));
    if(live && sessionCapture) {
        report.SetNamedValue(L"filterStatus",JsonValue::CreateStringValue(output.status()));
        report.SetNamedValue(L"filterFrames",JsonValue::CreateNumberValue(output.frames.load()));
        report.SetNamedValue(L"captureWidth",JsonValue::CreateNumberValue(output.width.load()));
        report.SetNamedValue(L"captureHeight",JsonValue::CreateNumberValue(output.height.load()));
    }
    rse::FrameInputs observed;
    if(live && sessionCapture && output.frames.load()) {
        observed.route=L"Windows Graphics Capture / D3D11";
        observed.mode=rse::reconstructionName(output.reconstruction.load());
        observed.color=true;
    } else if(live && game.layer() && !sessionCapture) {
        observed=rse::readFrameInputs(recording(index).parent_path()/L"rse-mode.log",sessionLogOffset);
    }
    JsonObject inputs;
    inputs.SetNamedValue(L"route",JsonValue::CreateStringValue(observed.route));
    inputs.SetNamedValue(L"modeObserved",JsonValue::CreateStringValue(observed.mode));
    inputs.SetNamedValue(L"modeRequested",JsonValue::CreateStringValue(rse::reconstructionName(game.reconstruction)));
    inputs.SetNamedValue(L"detailModelSelected",JsonValue::CreateStringValue((game.reconstruction==1 || game.reconstruction==3) &&
        (game.windowFilter || game.id==L"quake3")?L"curves-v1":L"classic-v1"));
    inputs.SetNamedValue(L"colorSpace",JsonValue::CreateStringValue(observed.color?L"SDR (sRGB assumed)":L"Unknown"));
    inputs.SetNamedValue(L"halfResolutionContacts",JsonValue::CreateBooleanValue(observed.contact));
    inputs.SetNamedValue(L"projectedShadowMask",JsonValue::CreateBooleanValue(observed.projectedShadow));
    inputs.SetNamedValue(L"depth",JsonValue::CreateBooleanValue(observed.depth));
    inputs.SetNamedValue(L"projection",JsonValue::CreateBooleanValue(observed.projection));
    inputs.SetNamedValue(L"normals",JsonValue::CreateBooleanValue(observed.normals));
    inputs.SetNamedValue(L"motionVectors",JsonValue::CreateBooleanValue(observed.motion));
    inputs.SetNamedValue(L"hudMask",JsonValue::CreateBooleanValue(observed.mask));
    inputs.SetNamedValue(L"lightSource",JsonValue::CreateBooleanValue(observed.light));
    inputs.SetNamedValue(L"materials",JsonValue::CreateBooleanValue(observed.materials));
    report.SetNamedValue(L"frameInputs",inputs);
    if(game.layer()) {
        auto stats=analyze(recording(index),240);
        if(!stats.samples.empty()) {
            JsonObject history;
            history.SetNamedValue(L"samples",JsonValue::CreateNumberValue(double(stats.samples.size())));
            history.SetNamedValue(L"fps",JsonValue::CreateNumberValue(stats.fps));
            history.SetNamedValue(L"p95ms",JsonValue::CreateNumberValue(stats.p95));
            history.SetNamedValue(L"maxMs",JsonValue::CreateNumberValue(stats.worst));
            report.SetNamedValue(L"lastRecordedPresents",history);
        }
    }
    auto dir=base/L"user-data/compat/reports";
    fs::create_directories(dir);
    GUID id{};
    check_hresult(CoCreateGuid(&id));
    auto path=dir/(L"diagnostics-"+std::wstring(to_hstring(id))+L".json");
    std::ofstream file(path,std::ios::binary);
    file<<to_string(report.Stringify());
    file.close();
    if(!file) throw hresult_error(E_FAIL,L"Could not write the report. Check the data folder.");
    return path;
}
