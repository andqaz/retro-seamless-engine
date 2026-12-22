/**
 * Настройки оболочки и окно сведений RSE. Связывает отдельные шаблоны WinUI
 * с библиотекой профилей, не изменяя параметры запуска конкретных игр.
 */
#define NOMINMAX
#include <windows.h>
#undef GetCurrentTime
#include <shellapi.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.UI.h>
#include <winrt/Microsoft.UI.Windowing.h>
#include <winrt/Microsoft.UI.Xaml.Controls.h>
#include <winrt/Microsoft.UI.Xaml.Controls.Primitives.h>
#include <winrt/Microsoft.UI.Xaml.Markup.h>
#include <winrt/Microsoft.UI.Xaml.Media.Imaging.h>
#include <fstream>
#include <sstream>
#include "dashboard.hpp"
#include "localization.hpp"

using namespace winrt;
using namespace Microsoft::UI::Xaml;
using namespace Controls;
namespace fs=std::filesystem;

namespace {
FrameworkElement templateView(const fs::path& file) {
    std::ifstream input(file);
    if(!input) throw hresult_error(E_FAIL,hstring(L"Missing "+file.filename().wstring()));
    std::ostringstream xml;
    xml<<input.rdbuf();
    return Markup::XamlReader::Load(rse::i18n::markup(xml.str())).as<FrameworkElement>();
}

Windows::Foundation::Uri iconUri(const fs::path& folder) {
    return Windows::Foundation::Uri(L"file:///"+(folder/L"RSE.png").generic_wstring());
}

void showAbout(FrameworkElement const& page,const fs::path& folder) {
    auto dialog=templateView(folder/L"About.xaml").as<ContentDialog>();
    dialog.XamlRoot(page.XamlRoot());
    dialog.RequestedTheme(page.ActualTheme());
    dialog.FindName(L"Logo").as<Image>().Source(Media::Imaging::BitmapImage(iconUri(folder)));
#ifdef RSE_PORTABLE
    const auto licenseFolder=folder.parent_path();
#else
    const auto& licenseFolder=folder;
#endif
    std::ifstream license(licenseFolder/L"LICENSE.txt",std::ios::binary);
    std::ostringstream terms;
    terms<<license.rdbuf();
    dialog.FindName(L"LicenseText").as<TextBlock>().Text(terms.str().empty()?
        to_hstring("RSE Source Available License 1.1 — LICENSE.txt"):to_hstring(terms.str()));
    dialog.ShowAsync();
}
}

void Dashboard::applySettings() {
    root.RequestedTheme(ElementTheme(library.theme));
    timer.Interval(library.statisticsInterval());
}

void Dashboard::setupSettings(Window const& window) {
    setupUpdates(window);
    const auto& folder=library.paths.resources;
    window.AppWindow().SetIcon((folder/L"RSE.ico").wstring());
    BitmapIconSource icon;
    icon.UriSource(iconUri(folder));
    icon.ShowAsMonochrome(false);
    root.FindName(L"Bar").as<TitleBar>().IconSource(icon);
    auto caption=window.AppWindow().TitleBar();
    auto updateCaption=[caption](FrameworkElement const& view,auto&&){
        using winrt::Windows::UI::Color;
        const bool dark=view.ActualTheme()==ElementTheme::Dark;
        const Color foreground=dark?Color{255,255,255,255}:Color{255,0,0,0};
        const Color transparent{0,255,255,255};
        // Сквозь фон виден системный материал. Красную подсветку закрытия задаёт Windows.
        caption.ButtonBackgroundColor(transparent);
        caption.ButtonInactiveBackgroundColor(transparent);
        caption.ButtonHoverBackgroundColor(Color{51,foreground.R,foreground.G,foreground.B});
        caption.ButtonPressedBackgroundColor(transparent);
        caption.ButtonForegroundColor(foreground);
        caption.ButtonInactiveForegroundColor(dark?Color{255,120,120,120}:Color{255,153,153,153});
        caption.ButtonHoverForegroundColor(foreground);
        caption.ButtonPressedForegroundColor(foreground);
    };
    root.ActualThemeChanged(updateCaption);
    applySettings();
    updateCaption(root,nullptr);
    root.FindName(L"Nav").as<NavigationView>().SelectionChanged(
        [this](auto&&,NavigationViewSelectionChangedEventArgs const& args){
            if(args.SelectedItem()!=root.FindName(L"Preferences")) return;
            auto host=root.FindName(L"SettingsPage").as<StackPanel>();
            if(host.Children().Size()) return;
            try {
                auto page=templateView(library.paths.resources/L"Settings.xaml");
                bindSettings(page);
                host.Children().Append(page);
            } catch(const hresult_error& e) {
                MessageBoxW(nullptr,e.message().c_str(),L"RSE settings",MB_ICONWARNING);
            }
        });
}

void Dashboard::bindSettings(FrameworkElement const& page) {
    bindUpdates(page);
    setupBackups(page);
    setupStorage(page);
    auto error=page.FindName(L"SettingsError").as<TextBlock>();
    page.FindName(L"SmoothFile").as<Button>().Click([error](auto&&,auto&&){
        wchar_t file[32768]{};
        const auto n=GetModuleFileNameW(nullptr,file,_countof(file));
        if(!n || n>=_countof(file)) {
            error.Text(rse::i18n::label(L"Cannot locate the launcher folder."));
            return;
        }
        auto tool=fs::path(file).parent_path()/L"RSESkin.exe";
        STARTUPINFOW startup{};
        startup.cb=sizeof(startup);
        PROCESS_INFORMATION child{};
        if(!CreateProcessW(tool.c_str(),nullptr,nullptr,nullptr,FALSE,CREATE_NO_WINDOW,
                           nullptr,nullptr,&startup,&child)) {
            error.Text(rse::i18n::label(L"Cannot start RSESkin.exe. Check the launcher folder."));
            return;
        }
        CloseHandle(child.hThread);
        CloseHandle(child.hProcess);
        error.Text(L"");
    });
    auto language=page.FindName(L"LanguageChoice").as<ComboBox>();
    language.SelectedIndex(rse::i18n::index(library.language));
    language.SelectionChanged([this,error](auto&& sender,auto&&) {
        auto box=sender.template as<ComboBox>();
        int id=box.SelectedIndex();
        if(id<0 || id>=int(std::size(rse::i18n::codes)) || id==rse::i18n::index(library.language)) return;
        auto previous=library.language;
        library.language=rse::i18n::codes[id];
        try { library.save(); error.Text(L""); }
        catch(const hresult_error& e) {
            library.language=previous;
            box.SelectedIndex(rse::i18n::index(previous));
            error.Text(rse::i18n::label(e.message().c_str()));
        }
    });
    auto persist=[this,error] {
        applySettings();
        try { library.save(); error.Text(L""); }
        catch(const hresult_error& e) { error.Text(rse::i18n::label(e.message().c_str())); }
    };
    auto bindChoice=[&](const wchar_t* name,int& choice){
        auto combo=page.FindName(name).as<ComboBox>();
        combo.SelectedIndex(choice);
        combo.SelectionChanged([&choice,persist](auto&& sender,auto&&){
            const int index=sender.template as<ComboBox>().SelectedIndex();
            if(index<0 || index>2 || index==choice) return;
            choice=index;
            persist();
        });
    };
    bindChoice(L"PreviewCache",library.previewCache);
    bindChoice(L"Theme",library.theme);
    bindChoice(L"WindowMode",library.windowMode);
    bindChoice(L"RefreshRate",library.refreshRate);
    bindChoice(L"ComparisonMode",library.comparisonMode);
    auto covers=page.FindName(L"Covers").as<ToggleSwitch>();
    covers.IsOn(library.showCovers);
    covers.Toggled([this,persist](auto&& sender,auto&&){
        if(library.showCovers==sender.template as<ToggleSwitch>().IsOn()) return;
        library.showCovers=sender.template as<ToggleSwitch>().IsOn();
        showArtwork();
        filterGames();
        persist();
    });
    const auto data=library.base/L"user-data/compat";
    page.FindName(L"DataPath").as<TextBlock>().Text(data.wstring());
    page.FindName(L"OpenData").as<Button>().Click([data,error](auto&&,auto&&){
        std::error_code ec;
        fs::create_directories(data,ec);
        if(ec || reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr,L"open",data.c_str(),nullptr,nullptr,SW_SHOWNORMAL))<=32)
            error.Text(rse::i18n::label(L"Could not open the data folder."));
        else error.Text(L"");
    });
    page.FindName(L"About").as<Button>().Click([this,error](auto&&,auto&&){
        try { showAbout(root,library.paths.resources); }
        catch(const hresult_error& e) { error.Text(rse::i18n::label(e.message().c_str())); }
    });
}
