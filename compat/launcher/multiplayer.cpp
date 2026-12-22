/**
 * Панель сетевого профиля WinUI. Отделяет редактирование параметров от
 * запуска игры и показывает, что проверяется локально без второго ПК.
 */
#define NOMINMAX
#include <windows.h>
#undef GetCurrentTime
#include <cmath>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Microsoft.UI.Xaml.Controls.h>
#include <winrt/Microsoft.UI.Xaml.Controls.Primitives.h>
#include "dashboard.hpp"
#include "localization.hpp"

using namespace winrt;
using namespace Microsoft::UI::Xaml;
using namespace Controls;

void Dashboard::setupNetwork() {
    root.FindName(L"Adapter").as<ComboBox>().SelectionChanged([this](auto&&,auto&&){save();});
    root.FindName(L"Join").as<CheckBox>().Click([this](auto&&,auto&&){save();});
    root.FindName(L"LocalPort").as<NumberBox>().ValueChanged([this](NumberBox const& box,auto&&){
        if(loading) return;
        const auto port=std::isfinite(box.Value())?std::round(box.Value()):27960.;
        if(port!=box.Value()) box.Value(port);
        else save();
    });
    root.FindName(L"Server").as<TextBox>().TextChanged([this](auto&&,auto&&){
        if(!loading && library.games[selected].network.server!=root.FindName(L"Server").as<TextBox>().Text().c_str())
            save();
    });
    root.FindName(L"RefreshNetwork").as<Button>().Click([this](auto&&,auto&&){
        loading=true;
        showNetwork();
        loading=false;
    });
    root.FindName(L"CheckNetwork").as<Button>().Click([this](auto&&,auto&&){
        auto result=root.FindName(L"NetworkResult").as<TextBlock>();
        const auto& game=library.games[selected];
        try {
            if(game.id==L"quake3") rse::net::quakeArgs(game.network,L"");
            result.Text(rse::net::checkLocal(game.network,game.id==L"quake3"));
        } catch(const hresult_error& e) { result.Text(rse::i18n::label(e.message().c_str())); }
    });
}

void Dashboard::showNetwork() {
    const auto& game=library.games[selected];
    auto& profile=game.network;
    auto list=root.FindName(L"Adapter").as<ComboBox>();
    list.Items().Clear();
    list.Items().Append(box_value(rse::i18n::label(L"Game default")));
    auto result=root.FindName(L"NetworkResult").as<TextBlock>();
    result.Text(L"");
    interfaces.clear();
    try { interfaces=rse::net::adapters(); }
    catch(const hresult_error& e) { result.Text(rse::i18n::label(e.message().c_str())); }
    int index=0;
    for(auto& entry:interfaces) {
        list.Items().Append(box_value(hstring(entry.label)));
        if(entry.id==profile.adapter) index=int(list.Items().Size())-1;
    }
    if(!index && !profile.adapter.empty()) {
        index=int(list.Items().Size());
        list.Items().Append(box_value(rse::i18n::label(L"Offline · reconnect or change adapter")));
    }
    list.SelectedIndex(index);
    root.FindName(L"QuakeNetwork").as<StackPanel>().Visibility(game.id==L"quake3"?Visibility::Visible:Visibility::Collapsed);
    root.FindName(L"LocalPort").as<NumberBox>().Value(profile.port);
    root.FindName(L"Join").as<CheckBox>().IsChecked(profile.join);
    root.FindName(L"Server").as<TextBox>().Text(profile.server);
    root.FindName(L"Server").as<TextBox>().IsEnabled(profile.join);
    root.FindName(L"NetworkSummary").as<TextBlock>().Text(index?rse::i18n::label(L"Selected IPv4 adapter"):rse::i18n::label(L"Game default"));
    root.FindName(L"NetworkInfo").as<TextBlock>().Text(game.id==L"quake3"?
        rse::i18n::label(L"Use a LAN or Internet server. Leave direct connection off to use the game browser."):
        (game.id==L"generals" || game.id==L"zero")?
        L"Choose Ethernet, Wi-Fi or a virtual LAN for Direct Connect. This updates both IP fields in Documents / Options.ini. Game default restores them on launch.":
        rse::i18n::label(L"Select the same LAN or virtual LAN as the other players. The adapter is saved in this PC’s network file on launch."));
}

void Dashboard::readNetwork() {
    auto& profile=library.games[selected].network;
    const int index=root.FindName(L"Adapter").as<ComboBox>().SelectedIndex();
    if(!index) profile.adapter.clear();
    else if(index>0 && size_t(index)<=interfaces.size()) profile.adapter=interfaces[index-1].id;
    auto port=root.FindName(L"LocalPort").as<NumberBox>().Value();
    if(std::isfinite(port) && port>=1 && port<=65535) profile.port=int(port);
    auto checked=root.FindName(L"Join").as<CheckBox>().IsChecked();
    profile.join=checked && checked.Value();
    auto server=root.FindName(L"Server").as<TextBox>();
    profile.server=server.Text();
    server.IsEnabled(profile.join);
    root.FindName(L"NetworkSummary").as<TextBlock>().Text(index?rse::i18n::label(L"Selected IPv4 adapter"):rse::i18n::label(L"Game default"));
    root.FindName(L"NetworkResult").as<TextBlock>().Text(L"");
}
