/**
 * Карточка экрана WinUI. Строит список пропорций из режимов устройства,
 * привязывает размеры в пикселях к профилю и защищает его от событий
 * SelectionChanged во время повторного заполнения списков.
 */
#define NOMINMAX
#include <windows.h>
#undef GetCurrentTime
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Microsoft.UI.Xaml.Controls.h>
#include <winrt/Microsoft.UI.Xaml.Controls.Primitives.h>
#include "dashboard.hpp"
#include "native_graphics.hpp"
#include "graphics_presets.hpp"
#include "localization.hpp"

using namespace winrt;
using namespace Microsoft::UI::Xaml::Controls;
namespace {
using rse::i18n::label;
using rse::ScreenMode;
std::wstring pixels(rse::Extent value) {
    return std::to_wstring(value.width)+L" × "+std::to_wstring(value.height);
}
struct Refresh {
    bool& active;
    explicit Refresh(bool& flag):active(flag){active=true;}
    ~Refresh(){active=false;}
};
}

void Dashboard::setupScreen() {
    root.FindName(L"ScreenMode").as<ComboBox>().SelectionChanged([this](auto&& sender,auto&&) {
        if(updatingScreen || loading)return;
        int index=sender.template as<ComboBox>().SelectedIndex();
        if(index<0 || index>3)return;
        auto& game=library.games.at(selected);
        game.screenMode=index==2 && rse::native::identify(game)==rse::native::Engine::Emperor?
            ScreenMode::Borderless:static_cast<ScreenMode>(index);
        if(game.screenMode==ScreenMode::Borderless) {
            game.displayFormat.clear();
            game.displaySize={};
            game.aspect=game.resolution=0;
        }
        rse::refreshPreset(game);
        loading=true;
        showGraphics();
        loading=false;
        commitProfile();
    });
    root.FindName(L"Aspect").as<ComboBox>().SelectionChanged([this](auto&&,auto&&) {
        if(updatingScreen || loading)return;
        {
            Refresh guard(updatingScreen);
            fillSizes(true);
        }
        save();
    });
    root.FindName(L"Resolution").as<ComboBox>().SelectionChanged([this](auto&& sender,auto&&) {
        if(updatingScreen || loading)return;
        int i=sender.template as<ComboBox>().SelectedIndex();
        if(i<0 || size_t(i)>=visibleSizes.size())return;
        auto& game=library.games.at(selected);
        game.displaySize=visibleSizes[i];
        game.aspect=game.resolution=0;
        save();
    });
}

void Dashboard::showScreen() {
    Refresh guard(updatingScreen);
    auto& game=library.games.at(selected);
    using Microsoft::UI::Xaml::Visibility;
    bool available=rse::controlsDisplay(game);
    root.FindName(L"ScreenCard").as<Border>().Visibility(available?Visibility::Visible:Visibility::Collapsed);
    if(!available)return;
    auto mode=root.FindName(L"ScreenMode").as<ComboBox>();
    auto aspect=root.FindName(L"Aspect").as<ComboBox>();
    auto resolution=root.FindName(L"Resolution").as<ComboBox>();
    mode.Items().Clear();
    const bool emperor=rse::native::identify(game)==rse::native::Engine::Emperor;
    for(auto name:{L"Automatic",L"Windowed"})mode.Items().Append(box_value(hstring(label(name))));
    if(!emperor)mode.Items().Append(box_value(hstring(label(L"Fullscreen"))));
    if(rse::supportsBorderless(game))mode.Items().Append(box_value(hstring(label(L"Borderless fullscreen"))));
    if(emperor && game.screenMode==ScreenMode::Fullscreen)game.screenMode=ScreenMode::Borderless;
    if(!emperor && size_t(game.screenMode)>=mode.Items().Size())game.screenMode=ScreenMode::Automatic;
    mode.SelectedIndex(emperor && game.screenMode==ScreenMode::Borderless?2:int(game.screenMode));
    mode.Visibility(rse::controlsMode(game)?Visibility::Visible:Visibility::Collapsed);
    screens=rse::displayCatalog(game);
    auto desktop=screens.current;
    auto format=rse::formatOf(desktop);
    root.FindName(L"DesktopSize").as<TextBlock>().Text(std::wstring(label(L"Desktop"))+L" · "+pixels(desktop)+L" · "+format);
    aspect.Items().Clear();
    aspect.Items().Append(box_value(hstring(label(L"All aspect ratios"))));
    int formatIndex=0;
    std::wstring previous;
    for(auto& item:screens.modes)if(previous!=item.format) {
        aspect.Items().Append(box_value(hstring(item.format)));
        if(item.format==game.displayFormat) formatIndex=int(aspect.Items().Size())-1;
        previous=item.format;
    }
    aspect.SelectedIndex(formatIndex);
    bool fixed=game.screenMode==ScreenMode::Borderless;
    aspect.IsEnabled(!fixed);
    resolution.IsEnabled(!fixed);
    fillSizes(false);
}

void Dashboard::fillSizes(bool selectFirst) {
    auto& game=library.games.at(selected);
    auto picker=root.FindName(L"Resolution").as<ComboBox>();
    auto group=root.FindName(L"Aspect").as<ComboBox>();
    std::wstring format;
    if(group.SelectedIndex()>0)format=unbox_value<hstring>(group.SelectedItem());
    if(selectFirst)game.displayFormat=format;
    picker.Items().Clear();
    visibleSizes.clear();
    auto wanted=game.displaySize;
    if(!wanted.width && (game.resolution || game.aspect))wanted=game.viewport();
    int chosen=-1;
    bool hasDesktop=false;
    auto add=[&](rse::Extent size,std::wstring text) {
        if(size.width==wanted.width && size.height==wanted.height)chosen=int(visibleSizes.size());
        visibleSizes.push_back(size);
        picker.Items().Append(box_value(hstring(text)));
    };
    auto desktop=screens.current;
    for(const auto& item:screens.modes) {
        if(!format.empty() && format!=item.format)continue;
        if(item.size.width==desktop.width && item.size.height==desktop.height)hasDesktop=true;
    }
    if(hasDesktop)add({},pixels(desktop)+L" · "+label(L"Current"));
    for(const auto& item:screens.modes) {
        if(!format.empty() && format!=item.format)continue;
        if(item.size.width==desktop.width && item.size.height==desktop.height) {
            if(wanted.width==desktop.width && wanted.height==desktop.height)chosen=0;
            continue;
        }
        std::wstring name=pixels(item.size)+L" · "+item.format;
        if(!item.physical)name+=L" · "+std::wstring(label(L"Window only"));
        add(item.size,name);
    }
    if(selectFirst || chosen<0) {
        chosen=visibleSizes.empty()?-1:0;
        if(chosen>=0) {
            game.displaySize=visibleSizes[chosen];
            game.aspect=game.resolution=0;
        }
    }
    picker.SelectedIndex(chosen);
    auto message=game.screenMode==ScreenMode::Fullscreen && game.enhance && game.windowFilter?
        L"Exclusive fullscreen skips screen effects. Use a borderless window to keep them.":
        game.screenMode==ScreenMode::Borderless?L"Fills the desktop without changing the monitor mode.":
        L"Windows display modes and compatible window sizes. The game may limit the final size.";
    root.FindName(L"DisplayInfo").as<TextBlock>().Text(label(message));
}
