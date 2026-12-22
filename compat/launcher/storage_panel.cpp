/**
 * Настройки хранения RSE. Показывает последнюю обратимую подготовку
 * каждой игры и отделяет откат конфигурации от очистки временных данных.
 */
#define NOMINMAX
#include <windows.h>
#undef GetCurrentTime
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Microsoft.UI.Xaml.Controls.h>
#include <winrt/Microsoft.UI.Xaml.Controls.Primitives.h>
#include "dashboard.hpp"
#include "localization.hpp"
#include "game_changes.hpp"
#include "storage_cleanup.hpp"

using namespace winrt;
using namespace Microsoft::UI::Xaml;
using namespace Controls;

void Dashboard::setupStorage(FrameworkElement const& page) {
    auto data=library.base/L"user-data/compat";
    auto list=page.FindName(L"ChangeList").as<ComboBox>();
    auto undo=page.FindName(L"UndoGame").as<Button>();
    auto status=page.FindName(L"ChangeStatus").as<TextBlock>();
    using Entry=std::pair<std::wstring,std::wstring>;
    auto choices=std::make_shared<std::vector<Entry>>();
    auto refreshList=[this,choices,data,list,undo,status] {
        list.Items().Clear();
        choices->clear();
        undo.IsEnabled(false);
        try {
            for(const auto& game:library.games) {
                if(game.external()) continue;
                auto versions=rse::GameChanges::history(data,game.id);
                if(versions.empty()) continue;
                const auto& version=versions.front();
                choices->emplace_back(game.id,version);
                auto date=version.substr(0,19);
                if(date.size()==19) date[13]=date[16]=L':';
                list.Items().Append(box_value(hstring(game.name+L" · "+date+L" UTC")));
            }
            if(!choices->empty()) {
                list.SelectedIndex(0);
                undo.IsEnabled(true);
            }
        } catch(const hresult_error& e) {status.Text(rse::i18n::label(e.message().c_str()));}
        catch(const std::filesystem::filesystem_error&) {status.Text(rse::i18n::label(L"Cannot read the game journal."));}
    };
    refreshList();
    root.FindName(L"Nav").as<NavigationView>().SelectionChanged(
        [this,refreshList](auto&&,NavigationViewSelectionChangedEventArgs const& args){
            if(args.SelectedItem()==root.FindName(L"Preferences")) refreshList();
        });
    page.FindName(L"ConfirmUndo").as<Button>().Click([this,choices,data,list,refreshList,status](auto&&,auto&&){
        auto index=static_cast<size_t>(list.SelectedIndex());
        if(index>=choices->size()) return;
        auto settings=root.FindName(L"SettingsPage").as<StackPanel>().Children().GetAt(0).as<FrameworkElement>();
        settings.FindName(L"UndoGame").as<Button>().Flyout().Hide();
        if(library.running()) {status.Text(rse::i18n::label(L"Close the game first."));return;}
        try {
            const auto& [id,version]=choices->at(index);
            auto count=rse::GameChanges::undo(data,id,version);
            status.Text(std::wstring(rse::i18n::label(L"Game files restored:"))+L" "+std::to_wstring(count));
            refreshList();
        } catch(const hresult_error& e) {status.Text(rse::i18n::label(e.message().c_str()));}
        catch(const std::filesystem::filesystem_error&) {status.Text(rse::i18n::label(L"Check file access and retry the restore."));}
    });
    page.FindName(L"PreviewCache").as<ComboBox>().SelectionChanged([this](auto&&,auto&&){previews.clear();});
    auto result=page.FindName(L"CleanupStatus").as<TextBlock>();
    page.FindName(L"ClearTemporary").as<Button>().Click([this,data,result](auto&&,auto&&){
        if(library.running()) {result.Text(rse::i18n::label(L"Close the game first."));return;}
        previews.clear();
        try {
            auto count=rse::clearTemporaryFiles(data);
            result.Text(std::wstring(rse::i18n::label(L"Preview cache cleared. Temporary files removed:"))+L" "+std::to_wstring(count));
        } catch(const std::filesystem::filesystem_error&) {result.Text(rse::i18n::label(L"Some temporary files could not be cleared."));}
    });
}
