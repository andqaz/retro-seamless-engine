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
#include <winrt/Microsoft.UI.Xaml.Media.h>
#include <algorithm>
#include <winrt/Windows.System.h>
#include <winrt/Microsoft.UI.Xaml.Input.h>
#include "dashboard.hpp"
#include "library_order.hpp"
#include "library_filters.hpp"
#include "graphics_presets.hpp"
#include "localization.hpp"
#include "steam_library.hpp"
#include "gog_library.hpp"
#pragma comment(lib,"ole32.lib")
#pragma comment(lib,"uuid.lib")

using namespace winrt;
using namespace Microsoft::UI::Xaml;
using namespace Controls;

namespace {
/// Находит область прокрутки внутри активного шаблона списка WinUI.
ScrollViewer listScroller(DependencyObject const& node) {
    if(auto viewer=node.try_as<ScrollViewer>()) return viewer;
    const auto count=Media::VisualTreeHelper::GetChildrenCount(node);
    for(int i=0;i<count;++i) {
        if(auto child=listScroller(Media::VisualTreeHelper::GetChild(node,i))) return child;
    }
    return nullptr;
}
}

void Dashboard::selectFirstGame() {
    auto nav=root.FindName(L"Nav").as<NavigationView>();
    auto welcome=root.FindName(L"Welcome").as<NavigationViewItem>();
    for(unsigned i=0;i<library.games.size();++i) {
        const auto& game=library.games[i];
        if(game.available && (library.librarySources & rse::sourceOf(game)) && game.selectionKey()==library.lastGame) {
            openGame(i);
            welcome.Visibility(Visibility::Collapsed);
            return;
        }
    }
    for(unsigned i=0;i<library.games.size();++i) {
        if(!library.games[i].available || !(library.librarySources & rse::sourceOf(library.games[i]))) continue;
        openGame(i);
        welcome.Visibility(Visibility::Collapsed);
        return;
    }
    for(unsigned i=0;i<library.games.size();++i)if(library.games[i].available){
        openGame(i);
        showHome();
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
    auto add=[this,search,report](const std::filesystem::path& path,unsigned app,const std::wstring& title,unsigned gog=0){
        try {
            auto previous=library.games.size();
            auto index=library.addGame(path,false,app);
            if(index!=previous && app && library.games[index].executable!=path) library.relocate(index);
            if(index==previous || gog) {
                auto& game=library.games[index];
                const auto oldId=game.gogId;
                if(index==previous && (app || gog))game.name=title;
                if(index==previous && (gog==1435828198u || gog==1441704824u || gog==1441704920u))
                    game.defaultFps=game.fps=120;
                game.gogId=gog;
                if(index==previous) {
                    // Для новой установки включаем эффекты без подготовки копии моделей.
                    game.quality=rse::Quality::Maximum;
                    rse::refreshPreset(game);
                }
                try { library.save(); }
                catch(...) {
                    if(index==previous)library.games.pop_back();
                    else game.gogId=oldId;
                    throw;
                }
            }
            search.Text(L"");
            filterGames();
            openGame(index);
            root.FindName(L"Welcome").as<NavigationViewItem>().Visibility(Visibility::Collapsed);
        } catch(const hresult_error& e) { report(e); }
    };
    auto steam=root.FindName(L"SteamLibrary").as<NavigationViewItem>();
    auto list=root.FindName(L"SteamList").as<ListView>();
    auto button=root.FindName(L"AddSteam").as<Button>();

    // Для локальной игры id указывает на профиль, для магазина — на товар.
    struct InstalledRow {unsigned source,id;std::wstring title;std::filesystem::path folder;};
    auto entries=std::make_shared<std::vector<InstalledRow>>();
    auto file=root.FindName(L"GogFile").as<Button>();
    auto order=root.FindName(L"ImportOrder").as<ComboBox>();
    for(unsigned i=2;i<=4;++i)order.Items().Append(box_value(hstring(rse::orderTitle(i))));
    order.SelectedIndex(library.importSort-2);
    auto refresh=[this,entries,list,report,file](){
        const auto mask=library.importSources;
        root.FindName(L"ImportSources").as<DropDownButton>().Content(box_value(hstring(rse::sourceTitle(mask))));
        file.Visibility(mask&rse::GogSource?Visibility::Visible:Visibility::Collapsed);
        list.Items().Clear();
        entries->clear();
        if(mask&rse::LocalSource){
            for(unsigned i=0;i<library.games.size();++i){
                const auto& game=library.games[i];
                if(game.available && rse::sourceOf(game)==rse::LocalSource)
                    entries->push_back({rse::LocalSource,i,game.name,game.executable});
            }
        }
        if(mask&rse::SteamSource){
            try{for(auto& game:rse::steam::installed())entries->push_back({rse::SteamSource,game.appId,game.title,game.folder});}
            catch(const hresult_error& e){report(e);}
        }
        if(mask&rse::GogSource){
            try{for(auto& game:rse::gog::installed())entries->push_back({rse::GogSource,game.id,game.title,game.exe});}
            catch(const hresult_error& e){report(e);}
        }
        std::stable_sort(entries->begin(),entries->end(),[this](const InstalledRow& a,const InstalledRow& b){
            return rse::libraryBefore(a.title,a.source,b.title,b.source,library.importSort);
        });
        for(const auto& entry:*entries)list.Items().Append(box_value(hstring(entry.title+L" · "+rse::sourceTitle(entry.source))));
        auto info=root.FindName(L"SteamInfo").as<TextBlock>();
        list.Visibility(entries->empty()?Visibility::Collapsed:Visibility::Visible);
        info.Text(rse::i18n::label(L"No completed installations found."));
        info.Visibility(entries->empty()?Visibility::Visible:Visibility::Collapsed);
    };
    nav.SelectionChanged([refresh,steam](auto&&,NavigationViewSelectionChangedEventArgs const& args){
        if(args.SelectedItem()==steam)refresh();
    });
    rse::bindSources(root.FindName(L"ImportFilters").as<StackPanel>(),library.importSources,[this,report,refresh](unsigned mask){
        const auto previous=library.importSources;
        library.importSources=mask;
        try{library.save();}
        catch(const hresult_error& e){library.importSources=previous;report(e);return false;}
        refresh();
        return true;
    });
    order.SelectionChanged([this,report,refresh](auto&& sender,auto&&){
        const auto index=sender.template as<ComboBox>().SelectedIndex();
        if(index<0)return;
        library.importSort=index+2;
        try{library.save();}catch(const hresult_error& e){report(e);}
        refresh();
    });
    file.Click([owner,add,report](auto&&,auto&&){

        try {
            auto path=chooseGog(owner);
            if(path.empty())return;
            auto entry=rse::gog::manifest(path);
            add(entry.exe,0,entry.title,entry.id);
        } catch(const hresult_error& e){report(e);}
    });
    button.IsEnabled(false);
    list.SelectionChanged([entries,button](auto&& sender,auto&&){
        const auto i=static_cast<size_t>(sender.template as<ListView>().SelectedIndex());
        button.IsEnabled(i<entries->size());
        const bool local=i<entries->size() && entries->at(i).source==rse::LocalSource;
        button.Content(box_value(hstring(rse::i18n::label(local?L"Open profile":L"Add to library"))));
    });
    button.Click([this,entries,add,list,search](auto&&,auto&&){
        auto selectedIndex=static_cast<size_t>(list.SelectedIndex());
        if(selectedIndex>=entries->size()) return;
        const auto& entry=entries->at(selectedIndex);

        if(entry.source==rse::LocalSource){search.Text(L"");openGame(entry.id);}
        else if(entry.source==rse::GogSource)add(entry.folder,0,entry.title,entry.id);
        else add(entry.folder,entry.id,entry.title);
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
    root.FindName(L"WelcomeSteam").as<Button>().Click([nav,steam](auto&&,auto&&){nav.SelectedItem(steam);});
    root.FindName(L"AddGame").as<Button>().Click([choose](auto&&,auto&&){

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
    root.FindName(L"ConfirmRemove").as<Button>().Click([this,nav,report](auto&&,auto&&){
        const auto key=unbox_value_or<hstring>(root.FindName(L"RemoveTitle").as<TextBlock>().Tag(),L"");
        root.FindName(L"RemoveGame").as<Button>().Flyout().Hide();
        auto index=selected;
        if(preparation.valid() || index>=library.games.size() ||
           library.games[index].selectionKey()!=key.c_str()) return;
        auto list=root.FindName(L"GameList").as<ListView>();
        const int row=list.SelectedIndex();
        auto viewer=listScroller(list);
        const double offset=viewer?viewer.VerticalOffset():0.;
        try { library.removeGame(index); }
        catch(const hresult_error& e) { report(e); return; }

        // После удаления индексы профилей смещаются. Выбираем соседнюю строку
        // в текущей выдаче и восстанавливаем прокрутку после разметки WinUI.
        selected=static_cast<unsigned>(library.games.size());
        nav.SelectedItem(nullptr);
        filterGames();
        const int count=static_cast<int>(list.Items().Size());
        if(count) {
            const int next=std::clamp(row,0,count-1);
            openGame(unbox_value<unsigned>(list.Items().GetAt(next)));
        } else {
            selectFirstGame();
        }
        if(viewer && count) {
            list.UpdateLayout();
            viewer.ChangeView(nullptr,std::min(offset,viewer.ScrollableHeight()),nullptr,true);
        }
    });
}
