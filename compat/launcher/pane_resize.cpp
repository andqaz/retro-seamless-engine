/**
 * Адаптивная строка поиска и граница библиотеки WinUI.
 * Координаты указателя измеряются относительно корневой сетки в DIP.
 * При перетаскивании меняется только представление, профиль записывается при отпускании.
 */
#define NOMINMAX
#include <windows.h>
#undef GetCurrentTime
#include <winrt/Windows.Foundation.h>
#include <winrt/Microsoft.UI.Input.h>
#include <winrt/Microsoft.UI.Xaml.Input.h>
#include <winrt/Microsoft.UI.Xaml.Controls.h>
#include <algorithm>
#include <cmath>
#include "dashboard.hpp"
#include "localization.hpp"

using namespace winrt::Microsoft::UI::Xaml;
using namespace Controls;

namespace {
double paneLimit(double width) {
    return std::clamp(width-300.,double(GameLibrary::minPane),double(GameLibrary::maxPane));
}
}

void Dashboard::arrangePane() {
    const double width=root.ActualWidth();
    if(width<=0)return;
    auto nav=root.FindName(L"Nav").as<NavigationView>();
    root.FindName(L"SideTools").as<Grid>().Visibility(nav.IsPaneOpen()?Visibility::Visible:Visibility::Collapsed);
    const auto captions=nav.IsPaneOpen()?Visibility::Visible:Visibility::Collapsed;
    for(auto name:{L"HomeLabel",L"GamesHeading"})
        root.FindName(name).as<TextBlock>().Visibility(captions);
    const double size=std::min(double(library.paneWidth),paneLimit(width));
    if(nav.OpenPaneLength()!=size)nav.OpenPaneLength(size);
    auto grip=root.FindName(L"PaneGrip").as<Border>();
    grip.Margin({size-4.,0,0,0});
    grip.Visibility(nav.IsPaneOpen()?Visibility::Visible:Visibility::Collapsed);
    auto search=root.FindName(L"GameSearch").as<TextBox>();
    search.Width(std::clamp(width-390.,160.,540.));
    root.FindName(L"Bar").as<TitleBar>().Subtitle(width<660?L"":rse::i18n::label(L"Compatibility Layer"));
}

void Dashboard::setupPaneResize() {
    auto nav=root.FindName(L"Nav").as<NavigationView>();
    auto update=[this](auto&&,auto&&){arrangePane();};
    root.SizeChanged(update);
    nav.Loaded(update);
    nav.PaneOpened(update);
    nav.PaneClosed(update);
    nav.DisplayModeChanged(update);
    auto grip=root.FindName(L"PaneGrip").as<Border>();
    auto line=root.FindName(L"PaneLine").as<Border>();
    // WinUI сам восстанавливает курсор при уходе указателя с границы панели.
    namespace PointerInput=winrt::Microsoft::UI::Input;
    grip.as<IUIElementProtected>().ProtectedCursor(
        PointerInput::InputSystemCursor::Create(PointerInput::InputSystemCursorShape::SizeWestEast));
    using Args=Input::PointerRoutedEventArgs;
    grip.PointerEntered([line](auto&&,Args const&) {
        line.Opacity(.65);
        SetCursor(LoadCursorW(nullptr,IDC_SIZEWE));
    });
    grip.PointerExited([this,line](auto&&,Args const&) {
        if(!panePointer)line.Opacity(0);
    });
    grip.PointerPressed([this,line](auto&& sender,Args const& args) {
        auto point=args.GetCurrentPoint(root);
        if(panePointer || !point.Properties().IsLeftButtonPressed())return;
        if(!sender.template as<Border>().CapturePointer(args.Pointer()))return;
        panePointer=point.PointerId();
        paneOffset=point.Position().X-root.FindName(L"Nav").as<NavigationView>().OpenPaneLength();
        line.Opacity(1);
        args.Handled(true);
    });
    grip.PointerMoved([this](auto&&,Args const& args) {
        SetCursor(LoadCursorW(nullptr,IDC_SIZEWE));
        if(!panePointer || args.Pointer().PointerId()!=panePointer)return;
        const auto x=args.GetCurrentPoint(root).Position().X-paneOffset;
        library.paneWidth=int(std::clamp(std::round(x),double(GameLibrary::minPane),paneLimit(root.ActualWidth())));
        arrangePane();
        args.Handled(true);
    });
    auto finish=[this,line](auto&&,Args const& args) {
        if(!panePointer || args.Pointer().PointerId()!=panePointer)return;
        panePointer=0;
        line.Opacity(0);
        commitProfile();
        args.Handled(true);
    };
    grip.PointerReleased(finish);
    grip.PointerCanceled(finish);
    grip.PointerCaptureLost(finish);
    root.FindName(L"GameSearch").as<TextBox>().GotFocus([this](auto&&,auto&&){
        root.FindName(L"Nav").as<NavigationView>().IsPaneOpen(true);
    });
}

