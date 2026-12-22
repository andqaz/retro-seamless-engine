/**
 * Управление библиотекой в NavigationView. Системный диалог выбирает файл
 * без запуска. Выбор и фильтрация строк реализованы в game_list.cpp.
 */
#define NOMINMAX
#include <windows.h>
#undef GetCurrentTime
#include <shobjidl.h>
#include <shellapi.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Microsoft.UI.Xaml.Controls.h>
#include <winrt/Microsoft.UI.Xaml.Controls.Primitives.h>
#include <winrt/Microsoft.UI.Xaml.Media.Imaging.h>
#include <winrt/Windows.System.h>
#include <winrt/Microsoft.UI.Xaml.Input.h>
#include "dashboard.hpp"
#include "localization.hpp"
#include "steam_library.hpp"
#pragma comment(lib,"ole32.lib")
#pragma comment(lib,"uuid.lib")

using namespace winrt;
using namespace Microsoft::UI::Xaml;
using namespace Controls;

void Dashboard::selectFirstGame() {
    auto nav=root.FindName(L"Nav").as<NavigationView>();
    auto welcome=root.FindName(L"Welcome").as<NavigationViewItem>();
    for(unsigned i=0;i<library.games.size();++i) {
        const auto& game=library.games[i];
        if(game.available && game.selectionKey()==library.lastGame) {
            openGame(i);
            welcome.Visibility(Visibility::Collapsed);
            return;
        }
    }
    for(unsigned i=0;i<library.games.size();++i) {
        if(!library.games[i].available) continue;
        openGame(i);
        welcome.Visibility(Visibility::Collapsed);
        return;
    }
    selected=0;
    welcome.Visibility(Visibility::Visible);
    nav.SelectedItem(welcome);
}

void Dashboard::profileMessage(const std::wstring& text,bool error) {
    auto bar=root.FindName(L"LaunchNotice").as<InfoBar>();
    bar.Severity(error?InfoBarSeverity::Error:InfoBarSeverity::Informational);
    bar.Message(text);
    const auto& game=library.games[selected];
    auto button=root.FindName(L"RepairPath").as<Button>();
    button.Visibility(error && game.external() && !library.installed(selected)?Visibility::Visible:Visibility::Collapsed);
    button.Content(box_value(game.steamId?rse::i18n::label(L"Rescan Steam"):rse::i18n::label(L"Locate game")));
    bar.IsOpen(!text.empty());
}

void Dashboard::locateGame(HWND owner) {
    const auto index=selected;
    try {
        const bool steam=library.games.at(index).steamId!=0;
        std::filesystem::path path;
        if(!steam) {
            path=chooseExe(owner,rse::i18n::label(L"Locate the game executable"));
            if(path.empty()) return;
        }
        library.relocate(index,path);
        root.FindName(L"GameSearch").as<TextBox>().Text(L"");
        filterGames();
        select(index);
        profileMessage(rse::i18n::label(L"Location verified. Your game settings and gallery are still linked."));
    } catch(const hresult_error& e) {profileMessage(rse::i18n::label(e.message().c_str()),true);}
    catch(const std::filesystem::filesystem_error&) {profileMessage(rse::i18n::label(L"Could not read this location. Check the drive and try again."),true);}
}

void Dashboard::setupLibrary(HWND owner) {
    for(auto id:{L"RepairPath",L"LocateGame"})
        root.FindName(id).as<Button>().Click([this,owner](auto&&,auto&&){locateGame(owner);});
    auto nav=root.FindName(L"Nav").as<NavigationView>();
    setupGameList();
    auto search=root.FindName(L"GameSearch").as<TextBox>();
    using Windows::System::VirtualKey;
    auto shortcut=[this](VirtualKey key,auto action) {
        Input::KeyboardAccelerator accelerator;
        accelerator.Key(key);
        accelerator.Modifiers(Windows::System::VirtualKeyModifiers::Control);
        accelerator.Invoked([action](auto&&,Input::KeyboardAcceleratorInvokedEventArgs const& args){
            args.Handled(true);
            action();
        });
        root.KeyboardAccelerators().Append(accelerator);
    };
    auto focusSearch=[this] {
        auto menu=root.FindName(L"Nav").as<NavigationView>();
        menu.IsPaneOpen(true);
        menu.UpdateLayout();
        auto field=root.FindName(L"GameSearch").as<TextBox>();
        field.Focus(FocusState::Keyboard);
        field.SelectAll();
    };
    shortcut(VirtualKey::F,focusSearch);
    // Выделяемый текст пути может перехватить Ctrl+F до акселератора окна.
    root.PreviewKeyDown([focusSearch](auto&&,Input::KeyRoutedEventArgs const& args){
        if(args.Key()==VirtualKey::F && (GetKeyState(VK_CONTROL)&0x8000) &&
           !(GetKeyState(VK_MENU)&0x8000) && !(GetKeyState(VK_SHIFT)&0x8000)) {
            args.Handled(true);
            focusSearch();
        }
    });
    search.KeyDown([this](auto&& sender,Input::KeyRoutedEventArgs const& args){
        auto field=sender.template as<TextBox>();
        if(args.Key()==VirtualKey::Escape && !field.Text().empty()) {
            field.Text(L"");
            args.Handled(true);
        } else if(args.Key()==VirtualKey::Enter) {
            args.Handled(true);
            auto menu=root.FindName(L"Nav").as<NavigationView>();
            auto list=root.FindName(L"GameList").as<ListView>();
            if(list.Items().Size()) {
                openGame(unbox_value<unsigned>(list.Items().GetAt(0)));
                if(menu.DisplayMode()!=NavigationViewDisplayMode::Expanded) menu.IsPaneOpen(false);
                root.FindName(L"Scroller").as<ScrollViewer>().ChangeView(nullptr,0.,nullptr,true);
                auto play=root.FindName(L"Play").as<Button>();
                if(play.IsEnabled()) play.Focus(FocusState::Keyboard);
            }
        }
    });
    search.TextChanging([this](auto&&,auto&&){filterGames(true);});
    filterGames();
    auto report=[owner](const hresult_error& e){
        MessageBoxW(owner,e.message().c_str(),L"RSE library",MB_OK|MB_ICONWARNING);
    };
    auto add=[this,search,report](const std::filesystem::path& path,unsigned app,const std::wstring& title){
        try {
            auto previous=library.games.size();
            auto index=library.addGame(path,false,app);
            if(index!=previous && app && library.games[index].executable!=path) library.relocate(index);
            if(index==previous) {
                if(app) library.games[index].name=title;
                try { library.save(); }
                catch(...) { library.games.pop_back(); throw; }
            }
            search.Text(L"");
            filterGames();
            openGame(index);
            root.FindName(L"Welcome").as<NavigationViewItem>().Visibility(Visibility::Collapsed);
        } catch(const hresult_error& e) { report(e); }
    };
    auto steam=root.FindName(L"SteamLibrary").as<Button>().Flyout();
    auto list=root.FindName(L"SteamList").as<ComboBox>();
    auto button=root.FindName(L"AddSteam").as<Button>();
    auto entries=std::make_shared<std::vector<rse::steam::Entry>>();
    steam.Opening([this,entries,list,report](auto&&,auto&&){
        list.Items().Clear();
        entries->clear();
        try { *entries=rse::steam::installed(); }
        catch(const hresult_error& e) { report(e); }
        for(const auto& entry:*entries) list.Items().Append(box_value(hstring(entry.title)));
        root.FindName(L"SteamInfo").as<TextBlock>().Text(entries->empty()?
            rse::i18n::label(L"No completed installations found."):rse::i18n::label(L"Uses Steam to launch. No game files are copied."));
    });
    button.IsEnabled(false);
    list.SelectionChanged([list,button](auto&&,auto&&){button.IsEnabled(list.SelectedIndex()>=0);});
    button.Click([entries,add,list,steam](auto&&,auto&&){
        auto selectedIndex=static_cast<size_t>(list.SelectedIndex());
        if(selectedIndex>=entries->size()) return;
        const auto& entry=entries->at(selectedIndex);
        steam.Hide();
        add(entry.folder,entry.appId,entry.title);
    });
    auto choose=[owner,report,add](auto&&,auto&&){
        try {
            auto exe=chooseExe(owner);
            if(!exe.empty()) add(exe,0,L"");
        } catch(const hresult_error& e) { report(e); }
    };
    root.FindName(L"WelcomeIcon").as<Image>().Source(Media::Imaging::BitmapImage(
        Windows::Foundation::Uri(L"file:///"+(library.paths.resources/L"RSE.png").generic_wstring())));
    shortcut(VirtualKey::O,[this,choose]{ if(!preparation.valid()) choose(nullptr,nullptr); });
    root.FindName(L"WelcomeAdd").as<Button>().Click(choose);
    root.FindName(L"WelcomeSteam").as<Button>().Flyout(steam);
    root.FindName(L"AddGame").as<Button>().Click([steam,choose](auto&&,auto&&){
        steam.Hide();
        choose(nullptr,nullptr);
    });
    root.FindName(L"RenameGame").as<Button>().Click([this,report](auto&&,auto&&){
        auto& game=library.games[selected];
        if(!game.external()) return;
        std::wstring name=root.FindName(L"LocalName").as<TextBox>().Text().c_str();
        if(name.find_first_not_of(L" \t")==std::wstring::npos) return;
        game.name.swap(name);
        try { library.save(); }
        catch(const hresult_error& e) { game.name.swap(name); report(e); return; }
        root.FindName(L"Title").as<TextBlock>().Text(game.name);
        filterGames();
    });
    auto removal=root.FindName(L"RemoveGame").as<Button>().Flyout();
    removal.Opening([this](auto&&,auto&&){
        const auto& game=library.games.at(selected);
        auto title=root.FindName(L"RemoveTitle").as<TextBlock>();
        title.Text(game.name);
        title.Tag(box_value(hstring(game.selectionKey())));
    });
    root.FindName(L"CancelRemove").as<Button>().Click([this](auto&&,auto&&){
        root.FindName(L"RemoveGame").as<Button>().Flyout().Hide();
    });
    root.FindName(L"ConfirmRemove").as<Button>().Click([this,nav,search,report](auto&&,auto&&){
        const auto key=unbox_value_or<hstring>(root.FindName(L"RemoveTitle").as<TextBlock>().Tag(),L"");
        root.FindName(L"RemoveGame").as<Button>().Flyout().Hide();
        auto index=selected;
        if(preparation.valid() || index>=library.games.size() ||
           library.games[index].selectionKey()!=key.c_str()) return;
        try { library.removeGame(index); }
        catch(const hresult_error& e) { report(e); return; }
        selected=0;
        nav.SelectedItem(nullptr);
        search.Text(L"");
        filterGames();
        selectFirstGame();
    });
}
