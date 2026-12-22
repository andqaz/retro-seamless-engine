/**
 * Панель резервирования в настройках WinUI. Обновляет список при открытии
 * и применяет проверенный снимок к навигации и настройкам без перезапуска.
 */
#define NOMINMAX
#include <windows.h>
#undef GetCurrentTime
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Microsoft.UI.Xaml.Controls.h>
#include <winrt/Microsoft.UI.Xaml.Controls.Primitives.h>
#include "dashboard.hpp"
#include "localization.hpp"

using namespace winrt;
using namespace Microsoft::UI::Xaml;
using namespace Controls;

void Dashboard::setupBackups(FrameworkElement const& page) {
    auto list=page.FindName(L"BackupList").as<ComboBox>();
    auto status=page.FindName(L"BackupStatus").as<TextBlock>();
    auto restore=page.FindName(L"RestoreBackup").as<Button>();
    auto history=std::make_shared<std::vector<std::wstring>>();
    status.Text(library.profileNotice);
    auto update=[this,history,list,status,restore] {
        restore.IsEnabled(false);
        list.Items().Clear();
        try {
            *history=library.backups();
            for(const auto& name:*history) {
                const auto kind=name.rfind(L' ');
                auto label=name;
                if(kind!=std::wstring::npos && kind+6<name.size() && name.size()>24) {
                    auto date=name.substr(0,23);
                    date[13]=date[16]=L':';
                    label=name.substr(kind+1,name.size()-kind-6)+L"  ·  "+date+L" UTC";
                }
                list.Items().Append(box_value(hstring(label)));
            }
            if(!history->empty()) list.SelectedIndex(0);
            restore.IsEnabled(!history->empty());
        } catch(const hresult_error& e) { status.Text(rse::i18n::label(e.message().c_str())); }
    };
    update();
    auto nav=root.FindName(L"Nav").as<NavigationView>();
    nav.SelectionChanged([this,update](auto&&,NavigationViewSelectionChangedEventArgs const& args){
        if(args.SelectedItem()==root.FindName(L"Preferences")) update();
    });
    page.FindName(L"BackupNow").as<Button>().Click([this,update,status](auto&&,auto&&){
        try {
            library.backupProfiles();
            status.Text(rse::i18n::label(L"Backup saved in the data folder under profile-backups."));
            update();
        } catch(const hresult_error& e) { status.Text(rse::i18n::label(e.message().c_str())); }
    });
    auto confirm=page.FindName(L"ConfirmRestore").as<Button>();
    if(!confirm) throw hresult_error(E_FAIL,rse::i18n::label(L"Restore confirmation is missing from Settings.xaml."));
    confirm.Click([this,history,list,status,update](auto&&,auto&&){
        const auto index=static_cast<size_t>(list.SelectedIndex());
        if(index>=history->size()) return;
        auto settings=root.FindName(L"SettingsPage").as<StackPanel>().Children().GetAt(0).as<FrameworkElement>();
        settings.FindName(L"RestoreBackup").as<Button>().Flyout().Hide();
        try {
            library.restoreProfiles(history->at(index));
            arrangePane();
            selected=0;
            auto menu=root.FindName(L"Nav").as<NavigationView>();
            root.FindName(L"GameSearch").as<TextBox>().Text(L"");
            filterGames();
            settings.FindName(L"PreviewCache").as<ComboBox>().SelectedIndex(library.previewCache);
            settings.FindName(L"LanguageChoice").as<ComboBox>().SelectedIndex(rse::i18n::index(library.language));
            settings.FindName(L"Theme").as<ComboBox>().SelectedIndex(library.theme);
            settings.FindName(L"WindowMode").as<ComboBox>().SelectedIndex(library.windowMode);
            settings.FindName(L"RefreshRate").as<ComboBox>().SelectedIndex(library.refreshRate);
            settings.FindName(L"ComparisonMode").as<ComboBox>().SelectedIndex(library.comparisonMode);
            settings.FindName(L"Covers").as<ToggleSwitch>().IsOn(library.showCovers);
            applySettings();
            settings.FindName(L"SettingsError").as<TextBlock>().Text(L"");
            selectFirstGame();
            menu.SelectedItem(root.FindName(L"Preferences"));
            status.Text(rse::i18n::label(L"Profiles restored. Startup window size applies on the next launch."));
            update();
        } catch(const hresult_error& e) { status.Text(rse::i18n::label(e.message().c_str())); }
    });
}
