/**
 * Адаптивная компоновка профиля RSE. Учитывает доступную ширину содержимого
 * после раскрытия панели NavigationView и масштабирования Windows.
 */
#include <winrt/Windows.Foundation.h>
#include <winrt/Microsoft.UI.Xaml.Controls.h>
#include "dashboard.hpp"
#include <algorithm>
#include <winrt/Windows.Foundation.Collections.h>

using namespace winrt::Microsoft::UI::Xaml;
using namespace Controls;

void Dashboard::arrange() {
    auto page=root.FindName(L"Page").as<Grid>();
    const double margin=root.ActualWidth()<641 ? 12 : 24;
    page.Padding({margin,margin,margin,margin});
    const double width=page.ActualWidth()-2*margin;
    const auto place=[&](const wchar_t* name,int lastColumn,bool below) {
        auto group=root.FindName(name).as<StackPanel>();
        Grid::SetColumn(group,below?0:lastColumn);
        Grid::SetColumnSpan(group,below?lastColumn+1:1);
        Grid::SetRow(group,below?1:0);
    };
    place(L"Filters",1,width<608);
    const bool narrow=width<730;
    const bool tiny=width<440;
    const auto header=root.FindName(L"GameHeader").as<Grid>();
    const double pad=narrow?14:28;
    header.Padding({pad,pad,pad,pad});
    header.ColumnSpacing(narrow?12:22);
    auto actions=root.FindName(L"Actions").as<StackPanel>();
    // В узкой карточке список остаётся рядом с действиями на отдельной строке.
    actions.Orientation(width<690?Orientation::Vertical:Orientation::Horizontal);
    Grid::SetColumn(actions,tiny?0:1);
    Grid::SetColumnSpan(actions,tiny?3:2);
    Grid::SetColumnSpan(root.FindName(L"HeroText").as<StackPanel>(),narrow?2:1);
    root.FindName(L"CompactTint").as<Border>().Visibility(narrow?Visibility::Visible:Visibility::Collapsed);
    root.FindName(L"Hero").as<Border>().Margin({narrow?0.:width*.28,0.,narrow?0.:-width*.18,0.});
    auto stats=root.FindName(L"HeroStats").as<Grid>();
    const bool wrapStats=width<590;
    stats.RowSpacing(wrapStats?10:0);
    for(int i=0;i<3;++i) {
        auto cell=root.FindName(L"HeroStat"+std::to_wstring(i)).as<Grid>();
        Grid::SetColumn(cell,wrapStats?3*(i%2):2*i);
        Grid::SetColumnSpan(cell,wrapStats?(i==2?6:3):2);
        Grid::SetRow(cell,wrapStats?i/2:0);
        cell.Children().GetAt(0).Visibility(tiny?Visibility::Collapsed:Visibility::Visible);
    }
    root.FindName(L"AnalysisHeader").as<Grid>().RowSpacing(width<608?8:0);
    root.FindName(L"Limit").as<Slider>().Visibility(width<600?Visibility::Collapsed:Visibility::Visible);
    auto cover=root.FindName(L"Artwork").as<Border>();
    Grid::SetRowSpan(cover,tiny?1:2);
    cover.Width(tiny?60:narrow?86:width<940?114:142);
    cover.Height(cover.Width()*1.5);
    const bool compact=width<560;
    root.FindName(L"Metrics").as<Grid>().RowSpacing(compact?8:0);
    for(int i=0;i<4;++i) {
        auto metric=root.FindName(L"Metric"+std::to_wstring(i)).as<StackPanel>();
        Grid::SetColumn(metric,compact?2*(i%2):i);
        Grid::SetColumnSpan(metric,compact?2:1);
        Grid::SetRow(metric,compact?i/2:0);
    }
}
