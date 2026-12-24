/**
 * Виртуализированный список игр WinUI. Хранит в ItemsSource индексы профилей,
 * заполняет только видимые контейнеры и освобождает обложки при прокрутке.
 * Смена фильтра не меняет открытый профиль и не запускает игру.
 */
#define NOMINMAX
#include "gog_art.hpp"
#include <windows.h>
#undef GetCurrentTime
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Storage.h>
#include <winrt/Windows.Storage.FileProperties.h>
#include <winrt/Windows.Storage.Streams.h>
#include <winrt/Microsoft.UI.Xaml.Automation.h>
#include <winrt/Microsoft.UI.Xaml.Controls.h>
#include <winrt/Microsoft.UI.Xaml.Controls.Primitives.h>
#include <winrt/Microsoft.UI.Xaml.Media.h>
#include <winrt/Microsoft.UI.Xaml.Media.Imaging.h>
#include <algorithm>
#include <cmath>
#include "dashboard.hpp"
#include "library_order.hpp"
#include "profile_archive.hpp"
#include "localization.hpp"

using namespace winrt;
using namespace Microsoft::UI::Xaml;
using namespace Controls;

namespace {
// Миниатюру предоставляет оболочка Windows. Не запускаем EXE и не удерживаем
// контейнер списка, который может быть переиспользован во время чтения.
fire_and_forget executableIcon(weak_ref<Image> target,std::wstring file) {
    using namespace Windows::Storage;
    using namespace Windows::Storage::FileProperties;
    try {
        // Оболочка может обрабатывать оконные сообщения при первом обращении.
        // Не вызываем её из ContainerContentChanging во время раскладки WinUI.
        winrt::apartment_context ui;
        co_await resume_background();
        std::error_code ec;
        if(!std::filesystem::is_regular_file(file,ec))co_return;
        auto source=co_await StorageFile::GetFileFromPathAsync(file);
        auto stream=co_await source.GetThumbnailAsync(ThumbnailMode::SingleItem,48);
        if(!stream)co_return;
        co_await ui;
        if(!target.get())co_return;
        Media::Imaging::BitmapImage bitmap;
        co_await bitmap.SetSourceAsync(stream);
        if(auto image=target.get())image.Source(bitmap);
    } catch(...) {
        OutputDebugStringW(L"Local executable icon unavailable. Using default game icon.\n");
    }
}

UIElement gameIcon(const Game& game,const std::filesystem::path& path) {
    if(path.empty()) {
        FontIcon icon;
        icon.FontSize(16);
        icon.Glyph(game.shooter()?L"\uE7C1":L"\uE7FC");
        if(game.steamId || !game.external())return icon;
        Grid view;
        Image image;
        image.Width(20);
        image.Height(20);
        image.ImageOpened([icon](auto&&,auto&&){icon.Visibility(Visibility::Collapsed);});
        view.Children().Append(icon);
        view.Children().Append(image);
        executableIcon(make_weak(image),game.executable.wstring());
        return view;
    }
    Image image;
    image.Width(20);
    image.Height(20);
    image.Stretch(Media::Stretch::UniformToFill);
    Media::Imaging::BitmapImage bitmap;
    bitmap.DecodePixelWidth(72);
    bitmap.UriSource(Windows::Foundation::Uri(L"file:///"+path.generic_wstring()));
    image.Source(bitmap);
    return image;
}
}

void Dashboard::setupGameList() {
    setupPaneResize();
    setupHome();
    auto nav=root.FindName(L"Nav").as<NavigationView>();
    auto list=root.FindName(L"GameList").as<ListView>();
    // PaneCustomContent измеряется с неограниченной высотой. Ограничиваем
    // список высотой окна за вычетом заголовка и нижних команд навигации.
    auto resize=[this](auto&&,auto&&) {
        auto menu=root.FindName(L"Nav").as<NavigationView>();
        auto pane=root.FindName(L"GamePane").as<Grid>();
        if(!pane.IsLoaded() || menu.ActualHeight()<=0) return;
        auto top=pane.TransformToVisual(menu).TransformPoint({0,0}).Y;
        auto buttons=root.FindName(L"SteamLibrary").as<NavigationViewItem>();
        const double footer=buttons.ActualHeight()+root.FindName(L"Preferences").as<NavigationViewItem>().ActualHeight()
            +root.FindName(L"Welcome").as<NavigationViewItem>().ActualHeight();
        const double available=std::max(0.,menu.ActualHeight()-top-footer-24.);
        if(std::abs(pane.Height()-available)>0.5) pane.Height(available);
    };
    nav.SizeChanged(resize);
    root.FindName(L"GamePane").as<Grid>().Loaded(resize);
    for(auto name:{L"Welcome",L"Preferences",L"SteamLibrary"})
        root.FindName(name).as<FrameworkElement>().SizeChanged(resize);
    list.ContainerContentChanging([this](auto&&,ContainerContentChangingEventArgs const& args) {
        auto row=args.ItemContainer();
        auto view=row.ContentTemplateRoot().try_as<Grid>();
        if(!view) return;
        auto icon=view.FindName(L"GameIcon").as<ContentControl>();
        icon.Content(nullptr);
        if(args.InRecycleQueue()) return;
        auto index=unbox_value<unsigned>(args.Item());
        if(index>=library.games.size()) return;
        const auto& game=library.games[index];
        view.FindName(L"GameName").as<TextBlock>().Text(game.name);
        Automation::AutomationProperties::SetName(row,game.name);
        ToolTipService::SetToolTip(row,box_value(hstring(game.name)));
        std::filesystem::path image;
        if(library.showCovers) {
            if(game.gogId)image=rse::gog::cache(library.base,game.gogId)/L"icon.png";
            if(game.steamId)image=rse::profiles::iconPath(library.base/L"user-data/compat/artwork",game.steamId);
            std::error_code ec;
            if(image.empty() || !std::filesystem::is_regular_file(image,ec))image=library.artwork(index);
        }
        icon.Content(gameIcon(game,image));
        args.Handled(true);
    });
    list.SelectionChanged([this](auto&& sender,auto&&) {
        auto item=sender.template as<ListView>().SelectedItem();
        if(!item) return;
        auto index=unbox_value<unsigned>(item);
        if(index!=selected || root.FindName(L"HomePage").as<StackPanel>().Visibility()==Visibility::Visible || root.FindName(L"Nav").as<NavigationView>().SelectedItem()) openGame(index);
    });
    list.ItemClick([this](auto&&,auto&&) {
        auto menu=root.FindName(L"Nav").as<NavigationView>();
        if(menu.DisplayMode()!=NavigationViewDisplayMode::Expanded) menu.IsPaneOpen(false);
    });
}

void Dashboard::filterGames(bool queryOnly) {
    // Half Life и stalker должны находить также Half-Life и S.T.A.L.K.E.R.
    auto compact=[](std::wstring value) {
        std::erase_if(value,[](wchar_t ch){return wcschr(L" \t.-_:",ch)!=nullptr;});
        return value;
    };
    const auto raw=root.FindName(L"GameSearch").as<TextBox>().Text();
    const auto query=compact(raw.c_str());
    auto list=root.FindName(L"GameList").as<ListView>();
    std::vector<unsigned> entries;
    entries.reserve(library.games.size());
    int current=-1;
    auto matches=[&](const wchar_t* text) {
        return FindStringOrdinal(FIND_FROMSTART,compact(text).c_str(),-1,query.c_str(),-1,TRUE)>=0;
    };
    for(unsigned i=0;i<library.games.size();++i) {
        const auto& game=library.games[i];
        if(!game.available || !(library.librarySources & rse::sourceOf(game))) continue;
        if(!query.empty() && !matches(game.name.c_str()) && !matches(game.executable.filename().c_str())) continue;
        entries.push_back(i);
    }
    // Меняем только представление. Индексы профилей и порядок добавления остаются стабильными.
    if(library.librarySort==1)std::reverse(entries.begin(),entries.end());
    if(library.librarySort>=2)std::stable_sort(entries.begin(),entries.end(),[&](unsigned a,unsigned b){
        const auto& x=library.games[a];
        const auto& y=library.games[b];
        return rse::libraryBefore(x.name,rse::sourceOf(x),y.name,rse::sourceOf(y),library.librarySort);
    });
    if(auto it=std::find(entries.begin(),entries.end(),selected);it!=entries.end())current=int(it-entries.begin());
    // Сохраняем источник и пул контейнеров между нажатиями клавиш.
    auto source=list.ItemsSource();
    using Item=Windows::Foundation::IInspectable;
    using Items=Windows::Foundation::Collections::IVector<Item>;
    if(queryOnly && source) {
        // Уточнение строки не всегда меняет выдачу. Сохраняем контейнеры,
        // прокрутку и фокус. Изменения самих профилей всегда обновляют строки.
        auto currentItems=source.as<Items>();
        if(currentItems.Size()==entries.size()) {
            unsigned pos=0;
            while(pos<entries.size() && unbox_value<unsigned>(currentItems.GetAt(pos))==entries[pos]) ++pos;
            if(pos==entries.size()) return;
        }
    }
    std::vector<Item> values;
    values.reserve(entries.size());
    for(auto index:entries) values.push_back(box_value(index));
    if(source) source.as<Items>().ReplaceAll(values);
    else list.ItemsSource(single_threaded_observable_vector<Item>(std::move(values)));
    if(root.FindName(L"HomePage").as<StackPanel>().Visibility()==Visibility::Visible)refreshHome();
    else if(!root.FindName(L"Nav").as<NavigationView>().SelectedItem())list.SelectedIndex(current);
    const auto count=list.Items().Size();
    root.FindName(L"GamesHeading").as<TextBlock>().Text(count?
        std::wstring(rse::i18n::label(L"Games"))+L" · "+std::to_wstring(count):query.empty()?rse::i18n::label(L"No games yet"):rse::i18n::label(L"No matches · Esc to clear"));
}

void Dashboard::openGame(unsigned index) {
    if(index>=library.games.size() || !library.games[index].available) return;
    auto nav=root.FindName(L"Nav").as<NavigationView>();
    auto list=root.FindName(L"GameList").as<ListView>();
    root.FindName(L"HomePage").as<StackPanel>().Visibility(Visibility::Collapsed);
    nav.SelectedItem(nullptr);
    root.FindName(L"Profile").as<StackPanel>().Visibility(Visibility::Visible);
    select(index);
    const auto key=library.games[index].selectionKey();
    if(key!=library.lastGame && library.profileNotice.empty()) {
        const auto previous=library.lastGame;
        library.lastGame=key;
        try { library.save(); }
        catch(const hresult_error& error) {
            library.lastGame=previous;
            profileMessage(error.message().c_str(),true);
        }
    }
    auto items=list.Items();
    for(unsigned i=0;i<items.Size();++i) {
        if(unbox_value<unsigned>(items.GetAt(i))!=index) continue;
        list.SelectedIndex(int(i));
        list.ScrollIntoView(items.GetAt(i));
        break;
    }
    root.FindName(L"Scroller").as<ScrollViewer>().ChangeView(nullptr,0.,nullptr,true);
}
