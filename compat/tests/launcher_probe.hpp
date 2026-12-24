/**
 * Измеритель WinUI для отдельной тестовой сборки. Проверяет готовность
 * поля ввода после первой раскладки и измеряет поиск с обновлением списка.
 * Работает только в каталоге стенда, созданном launcher_bench.py.
 */
#pragma once
#include <winrt/Microsoft.UI.Dispatching.h>
#include <winrt/Windows.UI.h>
#include <winrt/Microsoft.UI.Xaml.Controls.Primitives.h>
#include <winrt/Microsoft.UI.Xaml.Media.h>
#include <fstream>
#include <chrono>

namespace probe {
using namespace winrt;
using namespace Microsoft::UI::Xaml;
using namespace Controls;

inline double milliseconds(FILETIME t) {
    return (double(t.dwHighDateTime)*4294967296. + t.dwLowDateTime)/10000.;
}

struct Clock {
    double elapsed, cpu;
    Clock() {
        FILETIME start,end,kernel,user,now;
        check_bool(GetProcessTimes(GetCurrentProcess(),&start,&end,&kernel,&user));
        GetSystemTimePreciseAsFileTime(&now);
        elapsed=milliseconds(now)-milliseconds(start);
        cpu=milliseconds(kernel)+milliseconds(user);
    }
};

/// Сверяет палитру штатных кнопок после применения темы, включая потерю фокуса.
inline void checkCaption(Window const& window,ElementTheme theme) {
    const auto bar=window.AppWindow().TitleBar();
    const bool dark=theme==ElementTheme::Dark;
    const int ink=dark?255:0;
    auto check=[](auto const& value,int alpha,int channel) {
        if(!value) ExitProcess(43);
        const auto c=value.Value();
        if(c.A!=alpha || (alpha && (c.R!=channel || c.G!=channel || c.B!=channel))) ExitProcess(44);
    };
    check(bar.ButtonForegroundColor(),255,ink);
    check(bar.ButtonInactiveForegroundColor(),255,dark?120:153);
    check(bar.ButtonHoverForegroundColor(),255,ink);
    check(bar.ButtonPressedForegroundColor(),255,ink);
    check(bar.ButtonBackgroundColor(),0,0);
    check(bar.ButtonInactiveBackgroundColor(),0,0);
    check(bar.ButtonHoverBackgroundColor(),51,ink);
    check(bar.ButtonPressedBackgroundColor(),0,0);
}

// Эффективная ширина при 100, 125, 150 и 200 процентах и нижняя граница окна.
// Системный DPI и пользовательские настройки дисплея не изменяются.
inline void layout(Window window) {
    const auto root=window.Content().as<FrameworkElement>();
    auto nav=root.FindName(L"Nav").as<NavigationView>();
    auto list=root.FindName(L"GameList").as<ListView>();
    auto controls=root.FindName(L"ControlsPanel").as<StackPanel>();
    auto rows=root.FindName(L"BindingRows").as<StackPanel>().Children();
    if(rows.Size() || controls.Visibility()!=Visibility::Visible) ExitProcess(28);
    root.FindName(L"CompactTabs").as<ComboBox>().SelectedIndex(3);
    root.UpdateLayout();
    if(!rows.Size()) ExitProcess(29);
    root.FindName(L"CompactTabs").as<ComboBox>().SelectedIndex(0);
    auto reconstruction=root.FindName(L"Reconstruction").as<ComboBox>();
    if(reconstruction.Items().Size()!=4 || reconstruction.SelectedIndex()!=0) ExitProcess(38);
    root.FindName(L"Enhance").as<ToggleSwitch>().IsOn(true);
    if(!reconstruction.IsEnabled()) ExitProcess(39);
    reconstruction.SelectedIndex(3);
    DispatcherTimer steps;
    steps.Interval(std::chrono::milliseconds(450));
    steps.Tick([=,step=-5](auto const& sender,auto&&) mutable {
        if(step<0) {
            if(step==-5) {
                auto field=root.FindName(L"GameSearch").as<TextBox>();
                field.Text(L"Sample09");
                root.UpdateLayout();
                if(list.Items().Size()!=9) ExitProcess(36);
                auto first=list.ContainerFromIndex(0);
                field.Text(L"sample09");
                root.UpdateLayout();
                if(!first || list.ContainerFromIndex(0)!=first) ExitProcess(37);
                field.Text(L"");
            } else if(step==-4) {
                if(list.Items().Size()!=100 || list.SelectedIndex()!=0) ExitProcess(31);
                list.SelectedIndex(99);
                list.ScrollIntoView(list.Items().GetAt(99));
            } else if(step==-3) {
                auto last=list.ContainerFromIndex(99).as<ListViewItem>();
                auto label=last.ContentTemplateRoot().as<Grid>().FindName(L"GameName").as<TextBlock>();
                if(label.Text()!=L"Sample098" || root.FindName(L"Title").as<TextBlock>().Text()!=label.Text())
                    ExitProcess(32);
                auto quality=root.FindName(L"ModelQuality").as<ComboBox>();
                if(quality.Items().Size()!=5 || quality.SelectedIndex()!=0)ExitProcess(40);
                quality.SelectedIndex(4);
                list.SelectedIndex(98);
                if(quality.SelectedIndex()!=0)ExitProcess(41);
                list.SelectedIndex(99);
                if(quality.SelectedIndex()!=4)ExitProcess(42);
                quality.SelectedIndex(0);
                root.FindName(L"GameSearch").as<TextBox>().Text(L"nonexistent");
            } else if(step==-2) {
                if(list.Items().Size() || list.SelectedIndex()!=-1) ExitProcess(33);
                root.FindName(L"GameSearch").as<TextBox>().Text(L"");
            } else if(list.SelectedIndex()!=99) ExitProcess(34);
            ++step;
            return;
        }
        constexpr int widths[]={1160,928,773,580,500};
        auto theme=step<15?ElementTheme::Light:ElementTheme::Dark;
        int width=widths[(step/3)%5];
        auto check=[&](FrameworkElement const& element) {
            auto x=element.TransformToVisual(root).TransformPoint({0,0}).X;
            std::ofstream("bounds.txt",std::ios::app)<<width<<" "<<to_string(element.Name())<<" "<<x<<" "<<element.ActualWidth()<<"\n";
            if(element.ActualWidth()<=0 || x<-.5 || x+element.ActualWidth()>width+.5)
                ExitProcess(24);
        };
        if(step%3==0) {
            root.RequestedTheme(theme);
            root.Width(width);
            nav.IsPaneOpen(width>=1008);
            list.SelectedIndex(0);
        } else if(step%3==1) {
            if(root.FindName(L"Profile").as<StackPanel>().Visibility()!=Visibility::Visible) ExitProcess(35);
            if(reconstruction.SelectedIndex()!=3) ExitProcess(40);
            check(root.FindName(L"Play").as<Button>());
            check(root.FindName(L"Diagnostics").as<Button>());
            nav.SelectedItem(root.FindName(L"Preferences"));
        } else {
            auto views=root.FindName(L"SettingsPage").as<StackPanel>().Children();
            if(views.Size()!=1 || root.ActualTheme()!=theme) ExitProcess(25);
            checkCaption(window,theme);
            auto page=views.GetAt(0).as<FrameworkElement>();
            check(page.FindName(L"Theme").as<ComboBox>());
            check(page.FindName(L"BackupNow").as<Button>());
        }
        if(++step==30) {
            sender.template as<DispatcherTimer>().Stop();
            window.Close();
        }
    });
    steps.Start();
}

inline void measure(Window window) {
    auto root=window.Content().as<FrameworkElement>();
    auto search=root.FindName(L"GameSearch").as<TextBox>();
    root.UpdateLayout();
    if(!search.IsLoaded() || !search.IsEnabled() || search.ActualWidth()<40) ExitProcess(21);
    Clock ready;
    auto heading=root.FindName(L"GamesHeading").as<TextBlock>();
    auto list=root.FindName(L"GameList").as<ListView>();
    if(heading.Text()!=L"Games · 100" || list.Items().Size()!=100) ExitProcess(22);
    if(std::filesystem::exists("layout.flag")) {
        unsigned realized{};
        for(int i=0;i<100;++i) if(list.ContainerFromIndex(i)) ++realized;
        std::ofstream("realized.txt")<<realized;
        if(!realized || realized>=100) ExitProcess(30);
    }
    auto before=std::chrono::steady_clock::now();
    search.Text(L"Sample097");
    window.DispatcherQueue().TryEnqueue(Microsoft::UI::Dispatching::DispatcherQueuePriority::Low,[=]{
        root.UpdateLayout();
        double latency=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-before).count();
        if(heading.Text()!=L"Games · 1" || list.Items().Size()!=1) ExitProcess(23);
        auto row=list.ContainerFromIndex(0).as<ListViewItem>();
        auto name=row.ContentTemplateRoot().as<Grid>().FindName(L"GameName").as<TextBlock>();
        if(name.Text()!=L"Sample097") ExitProcess(26);
        search.Text(L"");
        root.UpdateLayout();
        std::ofstream("probe.txt")<<ready.elapsed<<" "<<latency<<"\n";
        if(std::filesystem::exists("layout.flag")) { layout(window); return; }
        if(!std::filesystem::exists("idle.flag")) { window.Close(); return; }
        DispatcherTimer timer;
        timer.Interval(std::chrono::seconds(60));
        timer.Tick([window,begin=Clock{}](auto const& sender,auto&&){
            sender.template as<DispatcherTimer>().Stop();
            Clock end;
            std::ofstream("probe.txt",std::ios::app)<<100.*(end.cpu-begin.cpu)/(end.elapsed-begin.elapsed)
                /GetActiveProcessorCount(ALL_PROCESSOR_GROUPS)<<"\n";
            window.Close();
        });
        timer.Start();
    });
}

/// Показывает тестовое окно без активации и ждёт обработки очереди интерфейса.
inline void start(Window const& window) {
    if(!std::filesystem::exists("bench.flag")) ExitProcess(20);
    window.Content().as<FrameworkElement>().Loaded([window](auto&&,auto&&) {
        window.DispatcherQueue().TryEnqueue(Microsoft::UI::Dispatching::DispatcherQueuePriority::Low,
            [window]{ measure(window); });
    });
    window.AppWindow().Show(false);
}
}
