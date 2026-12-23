/**
 * Панель графики WinUI. Связывает параметры профиля с выпадающими списками,
 * переключателями и предварительным расчётом фактической области вывода.
 */
#define NOMINMAX
#include <windows.h>
#undef GetCurrentTime
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Microsoft.UI.Xaml.Controls.h>
#include <winrt/Microsoft.UI.Xaml.Controls.Primitives.h>
#include "dashboard.hpp"
#include "localization.hpp"
#include "geometry_job.hpp"
#include "asset_pack.hpp"
#include "graphics_presets.hpp"
#include "preparation.hpp"
#include "sage_camera.hpp"
#include <winrt/Microsoft.UI.Xaml.Automation.h>

using namespace winrt;
using namespace Microsoft::UI::Xaml::Controls;

namespace {
constexpr int goldRates[]={60,75,90,100};
template<size_t N> int indexOf(const int (&values)[N],int value,int fallback) {
    for(int i=0;i<int(N);++i) if(values[i]==value) return i;
    return fallback;
}
std::wstring dimensions(rse::Extent size) {
    return std::to_wstring(size.width)+L" × "+std::to_wstring(size.height);
}
std::wstring filterName(int index) {
    return index?std::to_wstring(rse::filters[index])+L"× AF":rse::i18n::label(L"Game default");
}
}

void Dashboard::setupGraphics() {
    root.FindName(L"QualityPreset").as<ComboBox>().SelectionChanged([this](auto&&,auto&&){
        if(loading) return;
        int index=root.FindName(L"QualityPreset").as<ComboBox>().SelectedIndex();
        if(index<0 || index>static_cast<int>(rse::Quality::Custom)) return;
        auto& game=library.games[selected];
        if(index==static_cast<int>(game.quality)) return;
        loading=true;
        rse::applyQuality(game,static_cast<rse::Quality>(index));
        showGraphics();
        loading=false;
        save();
    });
    root.FindName(L"OfficialModels").as<ToggleSwitch>().Toggled([this](auto&& sender,auto&&){
        if(loading)return;
        auto& game=library.games[selected];
        if(!game.studioAvailable())return;
        game.officialModels=sender.template as<ToggleSwitch>().IsOn();
        describeGraphics();
        commitProfile();
    });
    setupScreen();
    auto filter=root.FindName(L"Filter").as<ComboBox>();
    for(int i=0;i<int(std::size(rse::filters));++i)
        filter.Items().Append(box_value(hstring(filterName(i))));
    for(auto control:{filter,root.FindName(L"LightingModel").as<ComboBox>(),root.FindName(L"ModelQuality").as<ComboBox>(),root.FindName(L"Reconstruction").as<ComboBox>(),root.FindName(L"GoldRate").as<ComboBox>()})
        control.SelectionChanged([this](auto&&,auto&&){save();});
    for(auto name:{L"DetailLevel",L"ColorLevel",L"EdgeLevel",L"RecoveryLevel",L"LightLevel",L"SurfaceLevel",L"GlowLevel",L"AtmosphereLevel"})
        root.FindName(name).as<Slider>().ValueChanged([this](auto&&,auto&&){save();});
    // Один регулятор управляет общим шейдером независимо от формата ресурсов.
    root.FindName(L"GeometryLevel").as<Slider>().ValueChanged([this](auto&& sender,auto&&) {
        if(loading)return;
        if(sender.template as<Slider>().Value()>0) {
            loading=true;
            if(!library.games[selected].neuralPass())
                root.FindName(L"WindowFilter").as<ToggleSwitch>().IsOn(true);
            root.FindName(L"Enhance").as<ToggleSwitch>().IsOn(true);
            loading=false;
        }
        save();
    });
    for(auto name:{L"Smooth",L"SmoothModels",L"HdTextures",L"WorldTextures",L"Effects",L"SourceShading",L"Enhance",L"ComparePass",L"WindowFilter"})
        root.FindName(name).as<ToggleSwitch>().Toggled([this](auto&&,auto&&){save();});
    auto preset=[this](const wchar_t* name,int index){
        root.FindName(name).as<Button>().Click([this,index](auto&&,auto&&){
            loading=true;
            root.FindName(L"Filter").as<ComboBox>().SelectedIndex(index);
            root.FindName(L"Smooth").as<ToggleSwitch>().IsOn(index!=0);
            loading=false;
            save();
        });
    };
    auto processing=[this](const wchar_t* name,int recovery,int lighting,int surface=0,int glow=0,int atmosphere=0){
        root.FindName(name).as<Button>().Click([this,recovery,lighting,surface,glow,atmosphere](auto&&,auto&&){
            loading=true;
            if(surface>0) {
                if(!library.games[selected].neuralPass()) root.FindName(L"WindowFilter").as<ToggleSwitch>().IsOn(true);
                root.FindName(L"DetailLevel").as<Slider>().Value(35);
                root.FindName(L"ColorLevel").as<Slider>().Value(20);
                root.FindName(L"EdgeLevel").as<Slider>().Value(30);
            }
            root.FindName(L"Enhance").as<ToggleSwitch>().IsOn(true);
            root.FindName(L"RecoveryLevel").as<Slider>().Value(recovery);
            root.FindName(L"LightLevel").as<Slider>().Value(lighting);
            root.FindName(L"SurfaceLevel").as<Slider>().Value(surface);
            root.FindName(L"GeometryLevel").as<Slider>().Value(0);
            root.FindName(L"AtmosphereLevel").as<Slider>().Value(atmosphere);
            root.FindName(L"GlowLevel").as<Slider>().Value(glow);
            loading=false;
            save();
        });
    };
    root.FindName(L"GeometryPass").as<Button>().Click([this](auto&&,auto&&){
        loading=true;
        if(!library.games[selected].neuralPass()) root.FindName(L"WindowFilter").as<ToggleSwitch>().IsOn(true);
        root.FindName(L"Enhance").as<ToggleSwitch>().IsOn(true);
        root.FindName(L"GeometryLevel").as<Slider>().Value(85);
        loading=false;
        save();
    });
    processing(L"AtmospherePass",45,10,20,35,80);
    processing(L"ReliefPass",70,8,65,45);
    processing(L"WindowRelief",70,8,65,45);
    processing(L"ClassicPass",0,0);
    processing(L"NaturalPass",50,35);
    processing(L"VividPass",80,65);
    preset(L"Original",0);
    preset(L"Balanced",2);
    preset(L"DetailPreset",4);
}

void Dashboard::showGraphics() {
    const auto& game=library.games[selected];
    showScreen();
    auto pack=root.FindName(L"OfficialModels").as<ToggleSwitch>();
    pack.Visibility(game.studioAvailable()?winrt::Microsoft::UI::Xaml::Visibility::Visible:winrt::Microsoft::UI::Xaml::Visibility::Collapsed);
    pack.IsOn(game.officialModels);
    pack.IsEnabled(game.studioAvailable() && rse::assets::available(game.steamId?game.executable:game.executable.parent_path()));
    root.FindName(L"Filter").as<ComboBox>().SelectedIndex(game.filter);
    root.FindName(L"Smooth").as<ToggleSwitch>().IsOn(game.smooth);
    root.FindName(L"Effects").as<ToggleSwitch>().IsOn(game.effects);
    using Microsoft::UI::Xaml::Visibility;
    const bool files=rse::geometry::supportsFiles(game);
    const bool source=!rse::geometry::sourceContent(game).empty();
    root.FindName(L"GeometryWarning").as<TextBlock>().Visibility(files?Visibility::Visible:Visibility::Collapsed);
    auto models=root.FindName(L"ModelQuality").as<ComboBox>();
    auto sourceShading=root.FindName(L"SourceShading").as<ToggleSwitch>();
    sourceShading.Visibility(((source && game.modelQuality) || game.studioAvailable())?Visibility::Visible:Visibility::Collapsed);
    auto lighting=root.FindName(L"LightingModel").as<ComboBox>();
    lighting.Visibility(game.studioAvailable()?Visibility::Visible:Visibility::Collapsed);
    lighting.SelectedIndex(game.lumen2?1:0);
    sourceShading.IsOn(game.studioAvailable()?game.preferStudio:game.effects);
    models.Visibility(files?Visibility::Visible:Visibility::Collapsed);
    models.Items().GetAt(4).as<ComboBoxItem>().Content(box_value(hstring(source?L"Ultra+":rse::i18n::label(L"Ultra+ · Dense"))));
    models.SelectedIndex(files?game.modelQuality:0);
    bool gold=game.steamId==10 || game.steamId==70;
    bool sage=game.steamId==24790;
    root.FindName(L"EngineOptions").as<StackPanel>().Visibility(gold?Visibility::Visible:Visibility::Collapsed);
    root.FindName(L"GoldRate").as<ComboBox>().Visibility(gold?Visibility::Visible:Visibility::Collapsed);
    root.FindName(L"GoldRate").as<ComboBox>().SelectedIndex(indexOf(goldRates,game.fps,3));
    root.FindName(L"LocalAdvice").as<TextBlock>().Text(source?rse::i18n::label(L"Source · Windowed and borderless modes support screen effects."):gold?
        rse::i18n::label(L"GoldSrc · The engine limit stays at or below 100 FPS. Choose 60 for a 60 Hz display."):
        sage?rse::i18n::label(L"SAGE · Original simulation rate. Changing the window size does not unlock game speed."):
        game.steamId==2229890?rse::i18n::label(L"Choose 32-bit color and Windowed Mode in Renegade Config. Use VSync to avoid uncapped rendering."):
        rse::i18n::label(L"Set resolution and controls in the game. For Enhance, choose a windowed SDR mode."));
    const bool camera=game.id==L"generals" || game.id==L"zero";
    const bool doom=game.id==L"doom";
    root.FindName(L"WorldRow").as<Grid>().Visibility(game.meshSupport()?Visibility::Visible:Visibility::Collapsed);
    root.FindName(L"WorldTextures").as<ToggleSwitch>().IsOn(game.worldTextures);
    root.FindName(L"TextureRow").as<Grid>().Visibility(game.meshSupport()?Visibility::Visible:Visibility::Collapsed);
    root.FindName(L"HdTextures").as<ToggleSwitch>().IsOn(game.hdTextures);
    root.FindName(L"BuildModels").as<Button>().Visibility(game.meshSupport() &&
        !rse::missingPacks(library.base/L"user-data/compat"/game.id,game.id,true,false,false).empty()
        ?Visibility::Visible:Visibility::Collapsed);
    root.FindName(L"MeshRow").as<Grid>().Visibility(game.meshSupport()?Visibility::Visible:Visibility::Collapsed);
    root.FindName(L"SmoothModels").as<ToggleSwitch>().IsOn(game.smoothModels);
    root.FindName(L"EffectsRow").as<Grid>().Visibility(camera || doom || game.steamId==4500 || game.id==L"quake3"?Visibility::Visible:Visibility::Collapsed);
    auto title=game.steamId==4500?rse::i18n::label(L"X-Ray dynamic sun and shadows"):camera?rse::i18n::label(L"Wide camera"):doom?rse::i18n::label(L"Ambient shadows and bloom"):rse::i18n::label(L"World lighting and shadows");
    root.FindName(L"EffectsTitle").as<TextBlock>().Text(title);
    Microsoft::UI::Xaml::Automation::AutomationProperties::SetName(root.FindName(L"Effects").as<ToggleSwitch>(),title);
    root.FindName(L"EffectsInfo").as<TextBlock>().Text(game.steamId==4500?rse::i18n::label(L"Use the R2 renderer with native sun shadows on small objects. Keeps a separate settings file when writable."):doom?rse::i18n::label(L"Use a separate UZDoom config for ambient occlusion, sprite shadows and bloom."):
        rse::i18n::label(L"Enable dynamic lights, detailed skies and smoother curves. Local play adds projected character shadows in a separate game folder."));
    root.FindName(L"Enhance").as<ToggleSwitch>().IsOn(game.enhance);
    root.FindName(L"DetailLevel").as<Slider>().Value(game.detail);
    root.FindName(L"ColorLevel").as<Slider>().Value(game.color);
    root.FindName(L"EdgeLevel").as<Slider>().Value(game.edges);
    root.FindName(L"RecoveryLevel").as<Slider>().Value(game.recovery);
    root.FindName(L"LightLevel").as<Slider>().Value(game.light);
    root.FindName(L"SurfaceLevel").as<Slider>().Value(game.surface);
    root.FindName(L"GlowLevel").as<Slider>().Value(game.glow);
    root.FindName(L"AtmosphereLevel").as<Slider>().Value(game.atmosphere);
    root.FindName(L"GeometryLevel").as<Slider>().Value(game.geometry);
    root.FindName(L"Reconstruction").as<ComboBox>().SelectedIndex(game.reconstruction);
    root.FindName(L"ComparePass").as<ToggleSwitch>().IsOn(game.split);
    auto external=root.FindName(L"WindowFilter").as<ToggleSwitch>();
    external.IsOn(game.windowFilter);
    external.IsEnabled(game.layer());
    describeGraphics();
}

void Dashboard::readGraphics() {
    auto& game=library.games[selected];
    auto update=[this](const wchar_t* name,int& value){
        const auto index=root.FindName(name).as<ComboBox>().SelectedIndex();
        if(index>=0) value=index;
    };
    const rse::VisualSettings previous=game;
    update(L"ModelQuality",game.modelQuality);
    update(L"Filter",game.filter);
    if(game.steamId==10 || game.steamId==70 || game.steamId==24790 || game.steamId==280 || game.steamId==220) {
        auto rate=unsigned(root.FindName(L"GoldRate").as<ComboBox>().SelectedIndex());
        if((game.steamId==10 || game.steamId==70) && rate<std::size(goldRates)) game.fps=goldRates[rate];
    }
    game.smooth=root.FindName(L"Smooth").as<ToggleSwitch>().IsOn();
    game.worldTextures=game.meshSupport() && root.FindName(L"WorldTextures").as<ToggleSwitch>().IsOn();
    game.hdTextures=game.meshSupport() && root.FindName(L"HdTextures").as<ToggleSwitch>().IsOn();
    game.smoothModels=game.meshSupport() && root.FindName(L"SmoothModels").as<ToggleSwitch>().IsOn();
    game.effects=root.FindName(rse::geometry::sourceContent(game).empty()?L"Effects":L"SourceShading").as<ToggleSwitch>().IsOn();
    game.preferStudio=!game.studioAvailable() || root.FindName(L"SourceShading").as<ToggleSwitch>().IsOn();
    game.windowFilter=!game.layer() || root.FindName(L"WindowFilter").as<ToggleSwitch>().IsOn();
    game.enhance=root.FindName(L"Enhance").as<ToggleSwitch>().IsOn();
    game.detail=int(root.FindName(L"DetailLevel").as<Slider>().Value());
    game.color=int(root.FindName(L"ColorLevel").as<Slider>().Value());
    game.edges=int(root.FindName(L"EdgeLevel").as<Slider>().Value());
    game.recovery=int(root.FindName(L"RecoveryLevel").as<Slider>().Value());
    game.light=int(root.FindName(L"LightLevel").as<Slider>().Value());
    game.surface=int(root.FindName(L"SurfaceLevel").as<Slider>().Value());
    game.geometry=int(root.FindName(L"GeometryLevel").as<Slider>().Value());
    game.atmosphere=int(root.FindName(L"AtmosphereLevel").as<Slider>().Value());
    game.glow=int(root.FindName(L"GlowLevel").as<Slider>().Value());
    update(L"Reconstruction",game.reconstruction);
    game.lumen2=game.studioAvailable() && root.FindName(L"LightingModel").as<ComboBox>().SelectedIndex()==1;
    game.split=root.FindName(L"ComparePass").as<ToggleSwitch>().IsOn();
    if(previous!=static_cast<const rse::VisualSettings&>(game)) rse::trackQuality(game);
    describeGraphics();
}

void Dashboard::describeGraphics() {
    const auto& game=library.games[selected];
    auto pack=root.FindName(L"OfficialModels").as<ToggleSwitch>();
    root.FindName(L"LightingModel").as<ComboBox>().IsEnabled(game.enhance && game.preferStudio);
    const bool installed=game.studioAvailable() && pack.IsEnabled();
    const bool active=installed && game.officialModels && game.enhance && game.preferStudio;
    auto note=!game.studioAvailable()?L"No supported official pack for this game. RSE effects work independently.":
        !installed?L"Valve HD is missing or incomplete. RSE will use the base models.":
        active?L"Valve HD models from your installation will be used.":
        L"Valve HD is installed. Requires GPU post-processing and world lighting.";
    root.FindName(L"PackInfo").as<TextBlock>().Text(rse::i18n::label(note));
    const auto level=static_cast<int>(game.quality);
    root.FindName(L"QualityPreset").as<ComboBox>().SelectedIndex(level);
    const wchar_t* help[]={
        rse::i18n::label(L"RSE visual effects off. Resolution and compatibility settings are kept."),
        rse::i18n::label(L"Light sharpening and filtering with a low GPU cost."),
        rse::i18n::label(L"Extra detail with restrained lighting where supported."),
        rse::i18n::label(L"Strongest recommended effects for this game. Check frame times."),
        rse::i18n::label(L"Choose individual effects in the sections below.")};
    std::wstring summary=help[level];
    const wchar_t* hints[]={rse::i18n::label(L"Use original game models."),rse::i18n::label(L"Smooth vertices without adding triangles."),
        rse::i18n::label(L"Add up to 12.5% more triangles on compatible surfaces."),rse::i18n::label(L"Add curvature on compatible surfaces."),rse::i18n::label(L"Up to 4× triangles in MDL and OGF. KFS and W3D retain the original triangle count.")};
    auto status=rse::geometry::summary(rse::geometry::plan(game,library.base));
    if(game.id==L"emperor" && game.modelQuality)
        status=(game.modelQuality==4?rse::i18n::label(L"XBF · Two passes, up to 16× triangles on smooth surfaces. TGA textures included. "):
                    rse::i18n::label(L"XBF models and TGA textures are prepared in a separate copy. "))+status;
    const bool files=rse::geometry::supportsFiles(game);
    std::wstring message=files?hints[game.modelQuality]:rse::i18n::label(L"Screen processing only. Model files stay unchanged.");
    if(!rse::geometry::sourceContent(game).empty())
        message=game.modelQuality==4?rse::i18n::label(L"Source · Adaptive subdivision and installed HD assets where available."):game.modelQuality?rse::i18n::label(L"Source · Vertex and normal smoothing. Triangle count stays unchanged."):
            rse::i18n::label(L"Source · Choose a model quality to prepare a separate mod.");
    if(game.studioAvailable() && game.preferStudio)
        message=game.enhance?L"Studio OpenGL · "+std::wstring(rse::i18n::label(L"World lighting and shadows")):rse::i18n::label(L"Off");
    if(game.meshSupport())message=rse::i18n::label(L"Model packs are available under Display and graphics.");
    if(!rse::geometry::sourceContent(game).empty())
        root.FindName(L"SourceShading").as<ToggleSwitch>().Visibility(game.modelQuality?winrt::Microsoft::UI::Xaml::Visibility::Visible:winrt::Microsoft::UI::Xaml::Visibility::Collapsed);
    auto screen=game.enhance && game.neuralPass()?game.geometry:0;
    root.FindName(L"GeometryStatus").as<TextBlock>().Text(std::wstring(message)+L" "+status);
    root.FindName(L"GeometryValue").as<TextBlock>().Text(screen?std::to_wstring(screen)+L"%":
        std::wstring(rse::i18n::label(L"Off")));
    if(game.worldTextures || game.smoothModels || game.hdTextures) {
        auto missing=rse::missingPacks(library.base/L"user-data/compat"/game.id,game.id,
                                       game.smoothModels,game.hdTextures,game.worldTextures);
        if(missing.empty()) summary+=rse::i18n::label(L" Local mod with separate saves.");
        else {
            auto packs=rse::availablePacks(library.base/L"user-data/compat"/game.id,game.id,
                                           game.smoothModels,game.hdTextures,game.worldTextures);
            summary+=rse::i18n::label(L" Missing optional files: ")+missing+L".";
            if(!packs) summary+=rse::i18n::label(L" Launching without model and texture packs.");
            else if(!game.network.join) {
                summary+=rse::i18n::label(L" Local mod with separate saves. Enabled:");
                if(packs&1) summary+=rse::i18n::label(L" models");
                if(packs&2) summary+=rse::i18n::label(L" skins");
                if(packs&4) summary+=rse::i18n::label(L" world");
                summary+=L".";
            }
        }
    }
    if(game.meshSupport() && game.network.join) summary+=rse::i18n::label(L" Local packs are unavailable for direct join.");
    root.FindName(L"QualityHelp").as<TextBlock>().Text(summary);
    root.FindName(L"DetailValue").as<TextBlock>().Text(std::to_wstring(game.detail)+L"%");
    root.FindName(L"ColorValue").as<TextBlock>().Text(std::to_wstring(game.color)+L"%");
    root.FindName(L"EdgeValue").as<TextBlock>().Text(std::to_wstring(game.edges)+L"%");
    root.FindName(L"RecoveryValue").as<TextBlock>().Text(std::to_wstring(game.recovery)+L"%");
    root.FindName(L"LightValue").as<TextBlock>().Text(std::to_wstring(game.light)+L"%");
    root.FindName(L"ComparePass").as<ToggleSwitch>().IsEnabled(game.enhance);
    using Microsoft::UI::Xaml::Visibility;
    root.FindName(L"TestScene").as<Button>().Visibility((game.shooter() || game.steamId==70 || game.steamId==10)?Visibility::Visible:Visibility::Collapsed);
    root.FindName(L"WindowRelief").as<Button>().Visibility(!game.neuralPass()?Visibility::Visible:Visibility::Collapsed);
    root.FindName(L"NeuralPanel").as<StackPanel>().Visibility(game.neuralPass()?Visibility::Visible:Visibility::Collapsed);
    root.FindName(L"EdgeRow").as<Grid>().Visibility(game.neuralPass()?Visibility::Visible:Visibility::Collapsed);
    root.FindName(L"CaptureInfo").as<TextBlock>().Visibility(game.windowFilter?Visibility::Visible:Visibility::Collapsed);
    describeGame();
    root.FindName(L"SurfaceValue").as<TextBlock>().Text(std::to_wstring(game.surface)+L"%");
    root.FindName(L"GlowValue").as<TextBlock>().Text(std::to_wstring(game.glow)+L"%");
    root.FindName(L"AtmosphereValue").as<TextBlock>().Text(std::to_wstring(game.atmosphere)+L"%");
    const bool supported=game.windowFilter || game.id==L"quake3";
    root.FindName(L"Reconstruction").as<ComboBox>().IsEnabled(game.enhance && supported);
    root.FindName(L"ReconstructionHint").as<TextBlock>().Text(!supported?
        rse::i18n::label(L"Enable the window filter for spatial or temporal reconstruction."):
        game.reconstruction==3?rse::i18n::label(L"For games already displaying 2×2 pixel blocks. Smooths diagonal corners without resizing the window."):
        game.reconstruction==2?rse::i18n::label(L"Experimental. Reuses matching pixels from the last frame. Falls back to one frame when motion is uncertain."):
        game.reconstruction==1?rse::i18n::label(L"Experimental. Compact model, thin-line protection and linear SDR lighting."):
        rse::i18n::label(L"Classic processing. No frame history."));
    root.FindName(L"GeometryHint").as<TextBlock>().Text(game.id==L"quake3" && !game.windowFilter?
        rse::i18n::label(L"OpenGL depth shading and contour smoothing. Set to zero to disable."):
        rse::i18n::label(L"Contour smoothing and surface shading from the image. Set to zero to disable."));
    using rse::i18n::label;
    auto setHeader=[this](const wchar_t* name,const std::wstring& value) {
        root.FindName(name).as<TextBlock>().Text(value);
    };
    setHeader(L"GameOrigin",game.steamId?L"Steam":label(L"Local game"));
    setHeader(L"HeroSize",rse::controlsDisplay(game)?dimensions(game.viewport()):label(L"Game default"));
    const bool limited=game.layer() || game.shooter() || game.steamId==70 || game.steamId==10;
    setHeader(L"HeroRate",limited?std::to_wstring(game.fps)+L" FPS":label(L"Game default"));
    std::wstring renderer=game.external()?label(L"Game default"):game.api;
    if(game.enhance && game.studioAvailable() && game.preferStudio) renderer=L"Studio OpenGL";
    else if(game.enhance && game.windowFilter) renderer=L"RSE · Direct3D 11";
    setHeader(L"HeroRenderer",renderer);
    std::wstring mode;
    auto add=[&](const std::wstring& item){
        if(!mode.empty()) mode+=L"  ·  ";
        mode+=item;
    };
    if(rse::controlsMode(game) && game.screenMode!=rse::ScreenMode::Automatic)
        add(label(game.screenMode==rse::ScreenMode::Windowed?L"Windowed":
            game.screenMode==rse::ScreenMode::Fullscreen?L"Fullscreen":L"Borderless fullscreen"));
    if(game.filter && (game.layer() || game.shooter())) add(filterName(game.filter));
    if(game.effects) {
        if(game.id==L"generals" || game.id==L"zero") add(label(L"Wide camera"));
        else if(game.steamId==4500) add(label(L"X-Ray dynamic sun and shadows"));
        else if(game.id==L"doom") add(label(L"Ambient shadows and bloom"));
        else if(game.id==L"quake3" || game.steamId==280 || game.steamId==220) add(label(L"World lighting and shadows"));
    }
    if(game.enhance) {
        if(active)add(L"Valve HD");
        if(game.studioAvailable() && game.preferStudio) {
            add(game.lumen2?L"RSE Lumen 2":L"RSE Lumen");
        }
        if(supported && game.reconstruction) add(label(game.reconstruction==1?L"Spatial · single frame":
            game.reconstruction==2?L"Temporal · two frames":L"Pixel grid · 2× blocks"));
        if(game.neuralPass()) {
            if(game.light) add(label(L"Shadow lift"));
            if(game.surface) add(label(L"Surface"));
            if(game.geometry) add(label(L"Geometry"));
            if(game.atmosphere) add(label(L"Atmosphere"));
            if(game.glow) add(label(L"Glow"));
            if(game.split) add(label(L"Split comparison"));
        }
    } else add(label(L"Off  ·  Original frame"));
    setHeader(L"Mode",mode.empty()?label(L"On  ·  Classic"):mode);
    for(auto name:{L"DetailLevel",L"ColorLevel",L"EdgeLevel",L"RecoveryLevel",L"LightLevel",L"SurfaceLevel",L"GlowLevel",L"AtmosphereLevel"})
        root.FindName(name).as<Slider>().IsEnabled(game.enhance);
    if(!game.layer() && !game.shooter()) return;
    auto view=game.viewport();
    if(game.id==L"generals" || game.id==L"zero")
        root.FindName(L"EffectsInfo").as<TextBlock>().Text(rse::i18n::label(L"Starting height ")+std::to_wstring(rse::sage::cameraHeight(view.width,view.height,232))+rse::i18n::label(L" · Maximum ")+
            std::to_wstring(rse::sage::cameraHeight(view.width,view.height))+rse::i18n::label(L". Use matching settings in multiplayer."));
    auto size=dimensions(view);
    root.FindName(L"VideoSummary").as<TextBlock>().Text(size+L"  ·  "+filterName(game.filter)+
        (game.smooth?rse::i18n::label(L"  ·  Smooth mips"):L""));
}
