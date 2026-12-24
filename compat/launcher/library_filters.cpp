/** Выбор источников в WinUI. Синхронизирует карточки и боковой список через Dashboard. */
#define NOMINMAX
#include <windows.h>
#undef GetCurrentTime
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Microsoft.UI.Xaml.Controls.Primitives.h>
#include <winrt/Microsoft.UI.Xaml.Automation.h>
#include "dashboard.hpp"
#include "library_filters.hpp"
#include "library_order.hpp"
#include "localization.hpp"
#include <array>
using namespace winrt;
using namespace Microsoft::UI::Xaml;
using namespace Controls;
using rse::i18n::label;

namespace rse {
constexpr unsigned sources[]={AllSources,LocalSource,SteamSource,GogSource};
std::wstring sourceTitle(unsigned mask){
    if(mask==AllSources)return label(L"All games");
    std::wstring title;
    for(auto bit:{LocalSource,SteamSource,GogSource}){
        if(!(mask&bit))continue;
        if(!title.empty())title+=L" + ";
        title+=bit==LocalSource?label(L"Local games"):bit==SteamSource?L"Steam":L"GOG";
    }
    return title;
}
const wchar_t* orderTitle(unsigned order){
    constexpr const wchar_t* names[]={L"Oldest added",L"Recently added",L"Name ↑",L"Name ↓",L"By source"};
    return label(names[order<std::size(names)?order:0]);
}
void bindSources(StackPanel const& panel,unsigned initial,std::function<bool(unsigned)> changed){
    struct State {
        unsigned mask;
        std::array<weak_ref<CheckBox>,std::size(sources)> boxes{};
    };
    auto state=std::make_shared<State>(State{initial});
    auto update=[state,changed](unsigned mask){
        if(!mask)mask=AllSources;
        if(mask!=state->mask && changed(mask))state->mask=mask;
        for(size_t i=0;i<state->boxes.size();++i)
            if(auto box=state->boxes[i].get())box.IsChecked((state->mask&sources[i])==sources[i]);
    };
    for(size_t i=0;i<std::size(sources);++i){
        const unsigned bit=sources[i];
        Grid row;
        row.MinWidth(230);
        CheckBox check;
        check.Content(box_value(hstring(sourceTitle(bit))));
        check.MinHeight(32);
        state->boxes[i]=make_weak(check);
        check.Click([state,bit,update](auto&&,auto&&){update(bit==AllSources?AllSources:state->mask^bit);});
        row.Children().Append(check);
        if(bit!=AllSources){
            Controls::Button only;
            only.Content(box_value(hstring(label(L"Only"))));
            only.HorizontalAlignment(HorizontalAlignment::Right);
            only.Padding({10,2,10,3});
            Automation::AutomationProperties::SetName(only,std::wstring(label(L"Only"))+L" "+sourceTitle(bit));
            only.Click([bit,update](auto&&,auto&&){update(bit);});
            row.Children().Append(only);
        }
        panel.Children().Append(row);
    }
    update(initial);
}
}

void Dashboard::setupFilters(){
    auto sources=root.FindName(L"HomeSources").as<DropDownButton>();
    auto order=root.FindName(L"HomeOrder").as<DropDownButton>();
    sources.Content(box_value(hstring(rse::sourceTitle(library.librarySources))));
    order.Content(box_value(hstring(rse::orderTitle(library.librarySort))));
    StackPanel panel;
    rse::bindSources(panel,library.librarySources,[this](unsigned mask){
        const auto previous=library.librarySources;
        library.librarySources=mask;
        try{library.save();}
        catch(const hresult_error& e){library.librarySources=previous;profileMessage(e.message().c_str(),true);return false;}
        root.FindName(L"HomeSources").as<DropDownButton>().Content(box_value(hstring(rse::sourceTitle(mask))));
        filterGames();
        return true;
    });
    Flyout fly;
    fly.Content(panel);
    sources.Flyout(fly);
    root.FindName(L"SideSources").as<Button>().Flyout(fly);
    MenuFlyout menu;
    for(unsigned index=0;index<5;++index){
        RadioMenuFlyoutItem option;
        option.Text(rse::orderTitle(index));
        option.GroupName(L"LibraryOrder");
        option.IsChecked(index==library.librarySort);
        option.Click([this,index](auto&&,auto&&){
            if(library.librarySort==index)return;
            library.librarySort=index;
            root.FindName(L"HomeOrder").as<DropDownButton>().Content(box_value(hstring(rse::orderTitle(index))));
            filterGames();
            try{library.save();}
            catch(const hresult_error& e){profileMessage(e.message().c_str(),true);}
        });
        menu.Items().Append(option);
    }
    order.Flyout(menu);
    root.FindName(L"SortLibrary").as<Button>().Flyout(menu);
}
