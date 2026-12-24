/**
 * Экран подготовки локальной игры. Файловые операции выполняются в фоне,
 * а навигация и запуск доступны только после публикации рабочей копии.
 */
#define NOMINMAX
#include <windows.h>
#undef GetCurrentTime
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Microsoft.UI.Xaml.Controls.h>
#include <winrt/Microsoft.UI.Xaml.Controls.Primitives.h>
#include "dashboard.hpp"
#include "localization.hpp"
#include "graphics_presets.hpp"
#include "local_emperor.hpp"

using namespace winrt;
using namespace Microsoft::UI::Xaml;
using namespace Controls;
namespace fs=std::filesystem;

void Dashboard::inspectInstallation() {
    preparedIndex=-1;
    installation={};
    const auto& game=library.games[selected];
    auto card=root.FindName(L"PreparationCard").as<Border>();
    card.Visibility(Visibility::Collapsed);
    if(!game.external() || game.steamId) return;
    if(rse::classic::matches(game)){
        card.Visibility(Visibility::Visible);
        root.FindName(L"PreparationTitle").as<TextBlock>().Text(L"Quake · Ironwail");
        root.FindName(L"PreparationInfo").as<TextBlock>().Text(rse::i18n::label(
            L"Use Ironwail with RSE lighting and textures in a separate copy, or start the original game."));
        return;
    }
    auto label=root.FindName(L"PreparationTitle").as<TextBlock>();
    auto info=root.FindName(L"PreparationInfo").as<TextBlock>();
    try {
        installation=rse::detectInstallation(game.executable);
        if(installation.id.empty() && installation.issue.empty()) {
            card.Visibility(Visibility::Visible);
            label.Text(rse::i18n::label(L"Original game"));
            info.Text(rse::i18n::label(L"Start directly without RSE filters or launch options."));
            return;
        }
        card.Visibility(Visibility::Visible);
        label.Text(rse::i18n::label(L"Local launch"));
        if(!installation.ready()) {
            info.Text(installation.issue+rse::i18n::label(L". The original executable remains available."));
            return;
        }
        if(installation.id==L"emperor" && rse::localEmperor(game)){
            const auto folder=rse::emperorData(game,library.base)/installation.id;
            preparedIndex=int(selected);
            label.Text(L"Emperor: Battle for Dune · Direct3D 7");
            info.Text(rse::i18n::label(rse::sameInstallation(folder,installation.exe)?
                L"The prepared copy is ready. Your original files stay separate.":
                L"Prepare & play copies game files to the RSE data folder and configures the engine. Saves in the copy can differ from the original."));
            return;
        }
        for(unsigned i=0;i<library.games.size();++i) {
            const auto& profile=library.games[i];
            if(profile.id!=installation.id) continue;
            auto folder=library.base/L"user-data/compat"/profile.id;
            label.Text(installation.id==L"quake"?L"Quake · Ironwail":profile.name+L" · Compatibility profile");
            if(fs::exists(folder) && (!profile.available || !rse::sameInstallation(folder,game.executable))) {
                info.Text(rse::i18n::label(L"Another copy already occupies this profile. The existing folder will be preserved."));
                return;
            }
            preparedIndex=int(i);
            if(installation.id==L"quake")
                info.Text(rse::i18n::label(L"Use Ironwail with RSE lighting and textures in a separate copy, or start the original game."));
            else if(profile.available) info.Text(rse::i18n::label(L"The prepared copy is ready. Your original files stay separate."));
            else info.Text(rse::i18n::label(L"Prepare & play copies game files to the RSE data folder and configures the engine. Saves in the copy can differ from the original."));
            return;
        }
    } catch(const std::exception&) {
        card.Visibility(Visibility::Visible);
        label.Text(rse::i18n::label(L"Local launch"));
        info.Text(rse::i18n::label(L"Cannot inspect the installation. Check the path and file permissions."));
    }
}

void Dashboard::beginPreparation() {
    if(preparation.valid() || preparedIndex<0 || library.running()) return;
    const bool separate=preparedIndex==int(selected) && installation.id==L"emperor";
    const auto data=separate?rse::emperorData(library.games[selected],library.base):library.base/L"user-data/compat";
    const auto index=unsigned(preparedIndex);
    auto info=root.FindName(L"PreparationInfo").as<TextBlock>();
    if(separate?fs::exists(data/installation.id):library.games[index].available) {
        if(!rse::sameInstallation(data/installation.id,installation.exe)) {
            info.Text(rse::i18n::label(L"Source changed. Reopen the profile to check the installation."));
            return;
        }
        if(separate){launch();return;}
        root.FindName(L"GameSearch").as<TextBox>().Text(L"");
        filterGames();
        openGame(index);
        if(selected==index) launch();
        return;
    }
    try {
        progress=std::make_shared<rse::CopyProgress>();
        preparation=std::async(std::launch::async,[source=installation,data,modules=library.paths.modules,state=progress]{
            init_apartment();
            rse::prepareInstallation(source,data,modules,*state);
        });
        root.FindName(L"Nav").as<NavigationView>().IsEnabled(false);
        root.FindName(L"PreparationBar").as<Grid>().Visibility(Visibility::Visible);
        pollPreparation();
    } catch(const std::exception&) {
        info.Text(rse::i18n::label(L"Unable to start preparation. The original game is available."));
    }
}

void Dashboard::pollPreparation() {
    if(!preparation.valid()) return;
    if(preparation.wait_for(std::chrono::seconds(0))!=std::future_status::ready) {
        auto bar=root.FindName(L"PreparationProgress").as<ProgressBar>();
        auto total=progress->total.load();
        bar.IsIndeterminate(total==0 || progress->buildingModels);
        if(total) bar.Value(std::min(100.,100.*progress->done.load()/total));
        auto text=progress->cancel?L"Cancelling…":progress->buildingModels?rse::i18n::label(L"Preparing 3D models…"):total?rse::i18n::label(L"Preparing game files…"):rse::i18n::label(L"Checking game files…");
        root.FindName(L"PreparationLabel").as<TextBlock>().Text(text);
        return;
    }
    root.FindName(L"Nav").as<NavigationView>().IsEnabled(true);
    root.FindName(L"PreparationBar").as<Grid>().Visibility(Visibility::Collapsed);
    if(geometryPending) {
        geometryPending=false;
        const bool cancelled=progress->cancel;
        progress.reset();
        try {
            preparation.get();
            describeGraphics();
            if(cancelled)profileMessage(rse::i18n::label(L"Geometry ready. Launch cancelled."));
            else launch(geometryShowcase,true);
        } catch(const hresult_error& e){
            if(!cancelled && library.games.at(selected).localModels())launch(geometryShowcase,true,true);
            else profileMessage(rse::i18n::label(e.message().c_str()),true);
        } catch(const std::exception&){profileMessage(rse::i18n::label(L"Cannot access the geometry copy."),true);}
        return;
    }
    if(progress->modelsOnly) {
        try {
            preparation.get();
            const auto& game=library.games.at(selected);
            if(rse::missingPacks(library.base/L"user-data/compat"/game.id,game.id,true,false,false).empty()) {
                root.FindName(L"BuildModels").as<Button>().Visibility(Visibility::Collapsed);
                describeGraphics();
                profileMessage(rse::i18n::label(L"Model pack ready. Enable Smooth 3D models to use it."));
            } else profileMessage(rse::i18n::label(L"No compatible models were found. Original models are still available."),true);
        } catch(const hresult_canceled&) { profileMessage(rse::i18n::label(L"Model preparation cancelled.")); }
          catch(const hresult_error& e) { profileMessage(rse::i18n::label(e.message().c_str()),true); }
          catch(const std::exception&) { profileMessage(rse::i18n::label(L"Could not prepare models. Check the archives and available disk space."),true); }
        progress.reset();
        return;
    }
    auto info=root.FindName(L"PreparationInfo").as<TextBlock>();
    try {
        preparation.get();
        if(preparedIndex<0 || installation.exe!=library.games[selected].executable) return;
        auto& game=library.games.at(preparedIndex);
        game.available=true;
        filterGames();
        if(progress->cancel) {
            info.Text(rse::i18n::label(L"Preparation completed. Launch cancelled."));
            return;
        }
        beginPreparation();
    } catch(const hresult_canceled&) {
        info.Text(rse::i18n::label(L"Preparation cancelled. The original installation was left unchanged."));
    } catch(const hresult_error& e) {
        info.Text(rse::i18n::label(e.message().c_str()));
    } catch(const fs::filesystem_error& e) {
        info.Text(std::wstring(rse::i18n::label(L"Could not prepare game files. Check access and free space. Error"))+L" "+std::to_wstring(e.code().value()));
    } catch(const std::exception&) {
        info.Text(rse::i18n::label(L"Preparation failed. You can still launch the original game."));
    }
    progress.reset();
}
