/**
 * Отображение профилей WinUI. За загрузку игры и сбор статистики отвечает
 * GameLibrary. Таймер обновляет только выбранную запись библиотеки.
 */
#define NOMINMAX
#include <windows.h>
#undef GetCurrentTime
#include <shellapi.h>
#include <microsoft.ui.xaml.window.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <cmath>
#include <winrt/Microsoft.UI.Windowing.h>
#include <winrt/Microsoft.UI.Dispatching.h>
#include <winrt/Microsoft.UI.Xaml.Controls.h>
#include <winrt/Microsoft.UI.Xaml.Controls.Primitives.h>
#include <winrt/Microsoft.UI.Xaml.Media.h>
#include <winrt/Microsoft.UI.Xaml.Media.Imaging.h>
#include <winrt/Microsoft.UI.Xaml.Shapes.h>
#include <winrt/Microsoft.UI.Xaml.Markup.h>
#include <winrt/Microsoft.UI.Xaml.Input.h>
#include <winrt/Microsoft.UI.Xaml.Automation.h>
#include <fstream>
#include <sstream>
#include <algorithm>
#include "dashboard.hpp"
#include "local_emperor.hpp"
#include "classic_quake.hpp"
#include "localization.hpp"
#include "geometry_job.hpp"
#include "steam_library.hpp"
#include "../bsp/cache.hpp"

using namespace winrt;
using namespace Microsoft::UI::Xaml;
using namespace Controls;
using namespace Windows::Foundation;
namespace {
template<class T> T get(FrameworkElement const& root, std::wstring_view key) {
    auto value=root.FindName(hstring(key));
    if(!value) throw hresult_error(E_FAIL,hstring(key));
    return value.as<T>();
}
std::wstring number(double x) {
    wchar_t buf[32]{};
    swprintf_s(buf,L"%.1f",x);
    return buf;
}
}
void Dashboard::setup(Window const &window) {
    std::ifstream input(library.paths.resources/L"Dashboard.xaml");
    if(!input) throw hresult_error(E_FAIL,rse::i18n::label(L"Missing Dashboard.xaml"));
    std::stringstream content;
    content<<input.rdbuf();
    rse::i18n::initialize(library.paths.resources,library.language);
    root=Markup::XamlReader::Load(rse::i18n::markup(content.str())).as<FrameworkElement>();
    const auto languageCode=rse::i18n::languageCode();
    root.Language(languageCode==L"zh"?L"zh-Hans":languageCode==L"pt"?L"pt-BR":languageCode.c_str());
    window.Content(root);
    window.SetTitleBar(get<TitleBar>(root,L"Bar"));
    setupProfileTabs();
    setupControls();
    setupGallery();
    setupGraphics();
    setupNetwork();
    auto nav=get<NavigationView>(root,L"Nav");
    HWND owner{};
    check_hresult(window.as<::IWindowNative>()->get_WindowHandle(&owner));
    setupLibrary(owner);
    setupSharing(owner);
    nav.SelectionChanged([this](NavigationView const&,NavigationViewSelectionChangedEventArgs const& args){
        get<StackPanel>(root,L"HomePage").Visibility(Visibility::Collapsed);
        const bool importing=args.SelectedItem()==root.FindName(L"SteamLibrary");
        get<StackPanel>(root,L"ImportPage").Visibility(importing?Visibility::Visible:Visibility::Collapsed);
        const bool settings=args.SelectedItem()==root.FindName(L"Preferences");
        get<StackPanel>(root,L"SettingsPage").Visibility(settings?Visibility::Visible:Visibility::Collapsed);
        const bool welcome=args.SelectedItem()==root.FindName(L"Welcome");
        get<StackPanel>(root,L"EmptyLibrary").Visibility(welcome?Visibility::Visible:Visibility::Collapsed);
        get<StackPanel>(root,L"Profile").Visibility(settings || welcome || importing?Visibility::Collapsed:Visibility::Visible);
        if(settings || welcome || importing) get<ListView>(root,L"GameList").SelectedIndex(-1);
        get<ScrollViewer>(root,L"Scroller").ChangeView(nullptr,0.,nullptr,true);
    });
    get<Grid>(root,L"Page").SizeChanged([this](auto&&,auto&&){arrange();});
    root.SizeChanged([this](auto&&,auto&&){arrange();});
    auto menu=get<Button>(root,L"Presets").Flyout().as<MenuFlyout>();
    for(auto const& entry:menu.Items()) {
        auto item=entry.as<MenuFlyoutItem>();
        const int fps=std::stoi(item.Name().c_str()+1);
        item.Click([this,fps](auto&&,auto&&){get<Slider>(root,L"Limit").Value(fps);});
    }
    get<NumberBox>(root,L"Fps").ValueChanged([this](NumberBox const& box,auto&&){
        if(loading) return;
        double value=std::isfinite(box.Value())?std::round(box.Value()):library.games[selected].fps;
        get<Slider>(root,L"Limit").Value(value);
        if(box.Value()!=value) box.Value(value);
    });
    get<ComboBox>(root,L"Period").SelectionChanged([this](auto&&,auto&&){
        if(loading) return;
        full=get<ComboBox>(root,L"Period").SelectedIndex()==1;
        library.games.at(selected).fullPeriod=full;
        commitProfile();
        modified={};
        refresh();
    });
    get<ComboBox>(root,L"Recording").SelectionChanged([this](auto&&,auto&&){
        if(loading) return;
        const auto i=static_cast<size_t>(get<ComboBox>(root,L"Recording").SelectedIndex());
        if(i>=recordings.size())return;
        library.games.at(selected).recordingName=i?recordings[i].filename().wstring():L"";
        commitProfile();
        cached={};
        modified={};
        refresh();
    });
    get<Button>(root,L"Export").Click([this](auto&&,auto&&){
        try {
            auto file=library.exportRecording(selected);
            history();
            get<TextBlock>(root,L"Hint").Text(std::wstring(rse::i18n::label(L"Saved"))+L"   /   "+file.wstring());
        } catch(std::filesystem::filesystem_error const&) {
            get<TextBlock>(root,L"Hint").Text(rse::i18n::label(L"Could not export this recording."));
        }
    });
    get<Button>(root,L"Play").Click([this,owner,last=DWORD{}](auto&&,auto&&) mutable {
        if(library.active>=0){
            if(library.running() && library.active==(preparedIndex>=0?preparedIndex:int(selected))){
                const DWORD pid=library.gamePid();
                if(pid && last==pid){
                    const auto question=rse::i18n::label(L"Force close the game? Unsaved progress will be lost.");
                    if(MessageBoxW(owner,question,L"RSE",MB_YESNO|MB_ICONWARNING|MB_DEFBUTTON2)==IDYES &&
                       !library.forceClose(pid))profileMessage(rse::i18n::label(L"Close the game first."),true);
                    last=0;
                }else{
                    last=pid;
                    if(!library.requestClose())profileMessage(rse::i18n::label(L"Close the game first."),true);
                }
            }
            refresh();
            return;
        }
        last=0;
        if(preparedIndex>=0) beginPreparation();
        else launch();
    });
    get<Button>(root,L"LaunchOriginal").Click([this](auto&&,auto&&){
        try { library.runOriginal(selected); refresh(); }
        catch(const hresult_error& e) { get<TextBlock>(root,L"PreparationInfo").Text(rse::i18n::label(e.message().c_str())); }
    });
    get<Button>(root,L"BuildModels").Click([this](auto&&,auto&&) {
        const auto& game=library.games.at(selected);
        if(!game.meshSupport() || preparation.valid()) return;
        if(library.running()) {profileMessage(rse::i18n::label(L"Close the game before preparing models."),true);return;}
        try {
            progress=std::make_shared<rse::CopyProgress>();
            progress->modelsOnly=true;
            auto folder=library.base/L"user-data/compat"/game.id;
            preparation=std::async(std::launch::async,[folder,md3=game.id==L"quake3",state=progress] {
                init_apartment();
                rse::prepareModels(folder,md3,*state);
            });
            get<NavigationView>(root,L"Nav").IsEnabled(false);
            get<Grid>(root,L"PreparationBar").Visibility(Visibility::Visible);
            pollPreparation();
        } catch(const std::exception&) {
            profileMessage(rse::i18n::label(L"Could not start model preparation."),true);
        }
    });
    get<Button>(root,L"CancelPreparation").Click([this](auto&&,auto&&){
        if(progress) progress->cancel=true;
    });
    get<Button>(root,L"Diagnostics").Click([this](auto&&,auto&&){
        try {
            const auto path=library.diagnostics(selected);
            profileMessage(L"Diagnostics saved locally: "+path.wstring());
        } catch(const hresult_error& e) {profileMessage(rse::i18n::label(e.message().c_str()),true);}
        catch(const std::filesystem::filesystem_error&) {profileMessage(rse::i18n::label(L"Cannot write to the reports folder."),true);}
    });
    get<Button>(root,L"Folder").Click([this](auto&&,auto&&){
        const auto& game=library.games[selected];
        auto dir=game.steamId?game.executable:game.external()?game.executable.parent_path():library.base/L"user-data/compat"/game.id;
        if(reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr,L"open",dir.c_str(),nullptr,nullptr,SW_SHOWNORMAL))<=32)
            profileMessage(rse::i18n::label(L"Cannot open the game folder. Check the location."),true);
    });
    auto resetProfile=[this](auto&&,auto&&){
        auto &g=library.games[selected];
        g.network={};
        g.fps=g.defaultFps;
        auto name=g.layout().name;
        g.layout()=rse::defaults(g.id);
        g.layout().controller=name==L"Gamepad";
        g.layout().name=name;
        g.trace=!g.external();
        if(g.external()) g.layout().modern=false;
        g.optimize=true;
        g.resolution=g.aspect=0;
        g.showFps=false;
        g.engineQuality=0;
        g.displaySize={};
        g.screenMode=rse::ScreenMode::Automatic;
        g.smooth=(!g.layer() && g.shooter()) || g.id==L"zero";
        g.filter=g.smooth?4:0;
        g.quality=rse::Quality::Custom;
        g.modelQuality=0;
        g.smoothModels=g.hdTextures=g.worldTextures=false;
        g.effects=false;
        g.windowFilter=!g.layer();
        g.enhance=g.id==L"zero";
        g.detail=35;
        g.color=20;
        g.edges=30;
        g.recovery=g.light=g.surface=g.glow=g.atmosphere=g.geometry=0;
        g.split=false;
        g.reconstruction=0;
        select(selected);
        save();
    };
    get<Button>(root,L"Reset").Click(resetProfile);
    get<Button>(root,L"LocalReset").Click(resetProfile);
    get<Slider>(root,L"Limit").ValueChanged([this](auto&&,auto&&){save();});
    get<ToggleSwitch>(root,L"Trace").Toggled([this](auto&&,auto&&){save();});
    get<ToggleSwitch>(root,L"Optimize").Toggled([this](auto&&,auto&&){save();});
    timer=DispatcherTimer();
    setupArtworkSearch(owner);
    setupSettings(window);
    timer.Tick([this](auto&&,auto&&){
        if(!loading && !updatingScreen && library.active<0 && screens.current.width &&
           (screens.current.width!=GetSystemMetrics(SM_CXSCREEN) || screens.current.height!=GetSystemMetrics(SM_CYSCREEN)) &&
           selected<library.games.size() && rse::controlsDisplay(library.games[selected]))showScreen();
        if(preparation.valid()) pollPreparation();
        // Другой обработчик мог первым обнаружить завершение игры.
        if(library.active>=0 || library.output.saved.load()!=seenPairs ||
           (!preparation.valid() && !get<Button>(root,L"Play").IsEnabled())) refresh();
        else if(get<StackPanel>(root,L"TabPage3").Visibility()==Visibility::Visible) updateDevice();
    });
    get<Grid>(root,L"Plot").SizeChanged([this](auto&&,SizeChangedEventArgs const& args){
        if(!loading && library.games[selected].layer() && args.NewSize().Width>0) refresh();
    });
    selectFirstGame();
    if(!library.profileNotice.empty()) nav.SelectedItem(root.FindName(L"Preferences"));
    window.AppWindow().Closing([this,weak=make_weak(window),closing=false](auto&&,auto const& args) mutable {
        if(closing) return;
        closing=true;
        timer.Stop();
        if(progress) progress->cancel=true;
        auto owner=weak.get();
        if(!owner) return;
        // WinUIEdit может ещё обслуживать выделение текста при Alt+F4.
        // Даём очереди обработать потерю фокуса до уничтожения XAML-дерева.
        auto search=get<TextBox>(root,L"GameSearch");
        search.Select(0,0);
        auto menu=get<NavigationView>(root,L"Nav");
        menu.IsPaneOpen(false);
        menu.IsEnabled(false);
        args.Cancel(owner.DispatcherQueue().TryEnqueue(Microsoft::UI::Dispatching::DispatcherQueuePriority::Low,
            [owner]{ owner.Close(); }));
    });
    timer.Start();
}
void Dashboard::select(unsigned index) {
    loading=true;
    selected=index;
    if(library.games[index].layer()) history();
    modified={};
    cached={};
    auto &g=library.games[index];
    profileMessage(L"");
    showArtwork();
    inspectInstallation();
    if(g.external()) {
        get<Button>(root,L"LocateGame").Content(box_value(g.steamId?rse::i18n::label(L"Rescan Steam"):rse::i18n::label(L"Locate game")));
        if(!library.installed(index))
            profileMessage(g.steamId?rse::i18n::label(L"Steam installation not found. Rescan after moving or reinstalling the game."):
                rse::i18n::label(L"Game file not found. Locate the EXE to keep your settings and screenshots."),true);
        get<TextBlock>(root,L"LocalType").Text(g.gogId?L"GOG":g.steamId?rse::i18n::label(L"Steam game"):rse::i18n::label(L"Local game"));
        get<TextBlock>(root,L"LocalPath").Text(g.executable.wstring());
        get<TextBox>(root,L"LocalName").Text(g.name);
    }
    showControls();
    get<TextBlock>(root,L"Title").Text(g.name);
    showGraphics();
    galleryDirty=true;
    if(get<StackPanel>(root,L"TabPage4").Visibility()==Visibility::Visible) loadGallery();
    if(g.layer()) showNetwork();
    get<TextBlock>(root,L"OptionHelp").Text((index==0 || g.id==L"zero")?rse::i18n::label(L"Limit the game to two logical processors."):
        index==1?rse::i18n::label(L"Adjust the camera projection for widescreen displays."):rse::i18n::label(L"Preserve the proportions of the interface."));
    get<TextBlock>(root,L"Option").Text((index==0 || g.id==L"zero")?rse::i18n::label(L"Two-core affinity"):index==1?rse::i18n::label(L"Wide projection"):rse::i18n::label(L"Correct HUD ratio"));
    get<Slider>(root,L"Limit").Value(g.fps);
    get<NumberBox>(root,L"Fps").Value(g.fps);
    get<ToggleSwitch>(root,L"Optimize").IsOn(g.optimize);
    get<ToggleSwitch>(root,L"Trace").IsOn(g.trace);
    get<TextBlock>(root,L"Hint").Text(rse::i18n::label(L"Profile changes are saved automatically and apply on the next launch."));
    loading=false;
    refresh();
}
void Dashboard::save() {
    if(loading) return;
    auto &g=library.games[selected];
    g.fps=int(get<Slider>(root,L"Limit").Value());
    g.optimize=get<ToggleSwitch>(root,L"Optimize").IsOn();
    g.trace=get<ToggleSwitch>(root,L"Trace").IsOn();
    readGraphics();
    if(g.layer()) readNetwork();
    get<NumberBox>(root,L"Fps").Value(g.fps);
    commitProfile();
}
void Dashboard::commitProfile() {
    try { library.save(); }
    catch(hresult_error const &e){
        get<TextBlock>(root,L"Hint").Text(rse::i18n::label(e.message().c_str()));
        controlMessage(e.message().c_str());
    }
}
void Dashboard::previewSteam(unsigned appId) {
    for(unsigned i=0;i<library.games.size();++i) {
        if(library.games[i].steamId!=appId)continue;
        openGame(i);
        if(selected==i)launch(true);
        return;
    }
    profileMessage(rse::i18n::label(L"Steam installation not found. Rescan after moving or reinstalling the game."),true);
}

void Dashboard::launch(bool showcase,bool prepared,bool skipModels) {
    if(preparation.valid() || library.running())return;
    const auto& profile=library.games.at(selected);
    if(profile.steamId && !prepared){
        try{
            if(!rse::steam::matchesInstallation(profile.steamId,profile.executable)){
                profileMessage(rse::i18n::label(L"Steam game unavailable. Use Rescan Steam to locate the current installation."),true);
                return;
            }
        }catch(const std::exception&){
            profileMessage(rse::i18n::label(L"Steam game unavailable. Use Rescan Steam to locate the current installation."),true);
            return;
        }
    }
    const auto lighting=rse::bsp::cache(library.base/L"user-data/compat"/profile.id,profile);
    const bool classic=profile.enhance && rse::classic::matches(profile);
    const bool bake=classic || (lighting.version && !lighting.ready());
    if(!prepared && (profile.modelQuality || bake)) {
        try {
            auto job=rse::geometry::plan(library.games.at(selected),library.base);
            if(job.level || bake) {
                progress=std::make_shared<rse::CopyProgress>();
                progress->buildingModels=true;
                preparation=std::async(std::launch::async,[job,lighting,bake,classic,game=profile,
                    base=library.base,port=library.paths.modules.parent_path()/L"ports/quake"]() mutable {
                    init_apartment();
                    if(job.level)rse::geometry::build(job);
                    if(classic){
                        auto dir=rse::classic::folder(game,base);
                        rse::classic::prepare(game,dir,port);
                        rse::classic::configure(game);
                        rse::bsp::cache(dir,game).prepare();
                    }else if(bake)lighting.prepare();
                });
                geometryPending=true;
                geometryShowcase=showcase;
                get<NavigationView>(root,L"Nav").IsEnabled(false);
                get<Grid>(root,L"PreparationBar").Visibility(Visibility::Visible);
                pollPreparation();
                return;
            }
        } catch(...) {profileMessage(rse::i18n::label(L"Could not start the geometry scan."),true);return;}
    }
    profileMessage(L"");
    try {
        if(library.games[selected].layer() && library.games[selected].trace) {
            std::error_code ec;
            auto previous=library.recording(selected);
            if(std::filesystem::exists(previous,ec) && std::filesystem::file_size(previous,ec)>16 && !ec)
                library.exportRecording(selected);
        }
        library.run(selected,showcase,skipModels);
        if(skipModels)profileMessage(rse::i18n::label(L"No compatible models were found. Original models are still available."),true);
        history();
        refresh();
    }
    catch(std::filesystem::filesystem_error const&){profileMessage(rse::i18n::label(L"Could not access the recording or game configuration."),true);}
    catch(hresult_error const &e){
        get<TextBlock>(root,L"Hint").Text(rse::i18n::label(e.message().c_str()));
        profileMessage(rse::i18n::label(e.message().c_str()),true);
        get<TextBlock>(root,L"NetworkResult").Text(rse::i18n::label(e.message().c_str()));
    }
}
void Dashboard::history() {
    const bool prior=loading;
    loading=true;
    auto list=get<ComboBox>(root,L"Recording");
    list.Items().Clear();
    recordings.clear();
    recordings.push_back(library.recording(selected));
    list.Items().Append(box_value(rse::i18n::label(L"Latest recording")));
    const auto dir=library.base/L"user-data/compat/reports";
    std::error_code ec;
    for(auto it=std::filesystem::directory_iterator(dir,ec);!ec && it!=std::filesystem::directory_iterator();it.increment(ec)) {
        auto file=it->path();
        if(file.extension()==L".csv" && file.filename().wstring().starts_with(library.games[selected].id+L"-"))
            recordings.push_back(file);
    }
    std::sort(recordings.begin()+1,recordings.end(),std::greater<>());
    for(size_t i=1;i<recordings.size();++i) {
        auto label=recordings[i].stem().wstring().substr(library.games[selected].id.size()+1);
        if(label.size()==19 && label[8]==L'-' && label[15]==L'-')
            label=label.substr(0,4)+L"-"+label.substr(4,2)+L"-"+label.substr(6,2)+L"   "+label.substr(9,2)+L":"+label.substr(11,2)+L":"+label.substr(13,2);
        list.Items().Append(box_value(label));
    }
    const auto& game=library.games.at(selected);
    int activeRecording=0;
    for(size_t i=1;i<recordings.size();++i)
        if(recordings[i].filename().wstring()==game.recordingName)activeRecording=int(i);
    list.SelectedIndex(activeRecording);
    full=game.fullPeriod;
    get<ComboBox>(root,L"Period").SelectedIndex(full?1:0);
    modified={};
    loading=prior;
}
void Dashboard::refresh() {
    if(!library.games[selected].available) return;
    updateDevice();
    bool busy=library.running();
    auto saved=library.output.saved.load();
    if(saved!=seenPairs) {
        seenPairs=saved;
        galleryDirty=true;
        if(get<StackPanel>(root,L"TabPage4").Visibility()==Visibility::Visible) loadGallery();
    }
    auto status=get<TextBlock>(root,L"WindowStatus");
    std::wstring text;
    if(busy && library.active==int(selected)) {
        text=library.sessionMode;
        if(library.sessionCapture) {
            const auto capture=library.output.status();
            text+=capture.empty()?L" · Waiting for capture":L" · "+capture;
        }
    }
    get<Button>(root,L"LocateGame").IsEnabled(!busy);
    get<Button>(root,L"RepairPath").IsEnabled(!busy);
    status.Text(text);
    status.Visibility(text.empty()?Visibility::Collapsed:Visibility::Visible);
    auto remove=get<Button>(root,L"RemoveGame");
    remove.Visibility(library.games[selected].external()?Visibility::Visible:Visibility::Collapsed);
    remove.IsEnabled(!busy && !preparation.valid());
    const bool stop=busy && library.gamePid() && library.active==(preparedIndex>=0?preparedIndex:int(selected));
    get<Button>(root,L"Play").IsEnabled(!busy || stop);
    get<Shapes::Path>(root,L"PlayIcon").Visibility(stop?Visibility::Collapsed:Visibility::Visible);
    get<FontIcon>(root,L"StopIcon").Visibility(stop?Visibility::Visible:Visibility::Collapsed);
    get<Button>(root,L"LaunchOriginal").IsEnabled(!busy);
    get<Button>(root,L"TestScene").IsEnabled(!busy);
    bool ready=preparedIndex>=0 && library.games[preparedIndex].available;
    if(!busy && preparedIndex==int(selected) && installation.id==L"emperor") {
        const auto folder=rse::emperorData(library.games[selected],library.base)/installation.id;
        ready=rse::sameInstallation(folder,installation.exe);
    }
    const auto label=stop?rse::i18n::label(L"Close game"):busy?rse::i18n::label(L"Game running"):preparedIndex>=0?
        installation.id==L"quake"?rse::i18n::label(L"Play with Ironwail"):
        (ready?rse::i18n::label(L"Play prepared copy"):rse::i18n::label(L"Prepare & play")):
        library.games[selected].enhance && rse::classic::matches(library.games[selected])?rse::i18n::label(L"Play with Ironwail"):
        library.games[selected].steamId?rse::i18n::label(L"Play via Steam"):rse::i18n::label(L"Launch game");
    get<TextBlock>(root,L"PlayLabel").Text(label);
    Automation::AutomationProperties::SetName(get<Button>(root,L"Play"),label);
    if(!library.games[selected].layer()) return;
    auto recording=get<ComboBox>(root,L"Recording").SelectedIndex();
    if(recording<0 || size_t(recording)>=recordings.size()) return;
    auto file=recordings[recording];
    std::error_code ec;
    const auto stamp=std::filesystem::last_write_time(file,ec);
    if(ec) cached={};
    else if(stamp!=modified || (busy && library.active==int(selected))) {
        cached=analyze(file,full?0:240);
        modified=stamp;
    }
    const auto &stats=cached;
    auto &s=stats.samples;
    bool live=recording==0 && library.active==int(selected) && library.games[selected].trace;
    double values[]={stats.fps,stats.low,stats.p95,stats.worst};
    for(unsigned i=0;i<4;i++) get<TextBlock>(root,L"Value"+std::to_wstring(i)).Text(s.empty()?L"—":number(values[i]));
    get<TextBlock>(root,L"Empty").Visibility(s.empty()?Visibility::Visible:Visibility::Collapsed);
    get<TextBlock>(root,L"Range").Text(s.empty()? rse::i18n::label(L"Enable recording and launch a game to collect frame times.") :
        std::wstring(live?L"Live  ·  ":recording?L"Archive  ·  ":L"Latest  ·  ")+
        std::to_wstring(s.size())+L" frames   ·   "+number(stats.seconds)+L" s   ·   "+std::to_wstring(stats.stalls)+L" over 50 ms");
    get<Button>(root,L"Export").IsEnabled(!s.empty() && !recording);
    auto chart=get<Shapes::Polyline>(root,L"Chart");
    Media::PointCollection points;
    const double maximum=std::max(1.,stats.worst*1.1);
    auto parent=chart.Parent();
    if(!parent) return;
    auto box=parent.as<Grid>();
    const auto width=std::max(0.,box.ActualWidth()-8);
    const auto height=std::max(0.,box.ActualHeight()-8);
    // Для длинных сессий сохраняем максимальный интервал каждого столбца графика.
    const size_t bins=std::min<size_t>(s.size(),std::max<size_t>(1,size_t(width)));
    for(size_t i=0;i<bins;++i) {
        auto peak=*std::max_element(s.begin()+i*s.size()/bins,s.begin()+(i+1)*s.size()/bins);
        points.Append({float(width*i/std::max<size_t>(1,bins-1)),
                       float(height*(1-peak/maximum))});
    }
    chart.Points(points);
}

void Dashboard::showArtwork() {
    auto banner=library.showCovers?library.artwork(selected,true):std::filesystem::path{};
    auto path=library.showCovers?library.artwork(selected):std::filesystem::path{};
    auto hero=get<Border>(root,L"Hero");
    hero.Background(nullptr);
    const bool useCover=banner.empty() || banner==path;
    if(useCover) banner=path;
    hero.Opacity(useCover?0.52:1.);
    const bool visible=!banner.empty();
    get<Border>(root,L"Hero").Visibility(visible?Visibility::Visible:Visibility::Collapsed);
    if(visible) {
        Media::Imaging::BitmapImage bitmap;
        bitmap.DecodePixelWidth(1600);
        bitmap.UriSource(Uri(L"file:///"+banner.generic_wstring()));
        Media::ImageBrush brush;
        brush.Stretch(Media::Stretch::UniformToFill);
        brush.ImageSource(bitmap);
        hero.Background(brush);
    }
    auto& game=library.games[selected];
    get<Button>(root,L"ClearArtwork").IsEnabled(!game.coverFile.empty() || !game.bannerFile.empty());
    get<Border>(root,L"Artwork").Visibility(path.empty()?Visibility::Collapsed:Visibility::Visible);
    auto cover=get<Image>(root,L"Cover");
    cover.Source(nullptr);
    cover.Stretch(Media::Stretch::Uniform);
    if(!path.empty()) {
        Media::Imaging::BitmapImage bitmap;
        bitmap.DecodePixelWidth(396);
        bitmap.UriSource(Uri(L"file:///"+path.generic_wstring()));
        cover.Source(bitmap);
    }
}
