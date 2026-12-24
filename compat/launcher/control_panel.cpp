/**
 * Управление именованными раскладками игры. Изменения записываются в профиль
 * для следующего запуска. Удаление требует подтверждения в редакторе.
 */
#define NOMINMAX
#include <windows.h>
#undef GetCurrentTime
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Microsoft.UI.Xaml.Controls.h>
#include <winrt/Microsoft.UI.Xaml.Controls.Primitives.h>
#include "dashboard.hpp"
#include "local_emperor.hpp"
#include "localization.hpp"
#include "gamepad.hpp"

using namespace winrt;
using namespace Microsoft::UI::Xaml;
using namespace Controls;

void Dashboard::controlMessage(const std::wstring& text) {
    auto message=root.FindName(L"ProfileMessage").as<TextBlock>();
    message.Text(text);
    message.Visibility(text.empty()?Visibility::Collapsed:Visibility::Visible);
}

void Dashboard::editLayout(ProfileEdit mode) {
    editMode=mode;
    auto& game=library.games[selected];
    auto box=root.FindName(L"LayoutName").as<TextBox>();
    auto name=game.layout().name;
    bool deleting=mode==ProfileEdit::Delete;
    controlMessage(deleting?rse::i18n::label(L"Delete this profile? Other profiles will be kept."):L"");
    root.FindName(L"EditLayout").as<Grid>().Visibility(Visibility::Visible);
    box.IsReadOnly(deleting);
    box.Text(mode==ProfileEdit::Create?L"":mode==ProfileEdit::Copy?name.substr(0,33)+L" copy":name);
    root.FindName(L"ApplyLayout").as<Button>().Content(box_value(hstring(deleting?rse::i18n::label(L"Delete"):mode==ProfileEdit::Rename?rse::i18n::label(L"Rename"):rse::i18n::label(L"Create"))));
    if(!deleting) {
        box.Focus(FocusState::Programmatic);
        box.SelectAll();
    }
}

void Dashboard::applyLayout() {
    auto& game=library.games[selected];
    auto& list=game.layouts;
    std::wstring name=root.FindName(L"LayoutName").as<TextBox>().Text().c_str();
    if(editMode==ProfileEdit::Delete) {
        if(list.size()==1) return;
        list.erase(list.begin()+game.current);
        game.current=0;
    } else if(editMode==ProfileEdit::Rename) {
        auto check=list;
        check.erase(check.begin()+game.current);
        if(!rse::addLayout(check,game.layout(),name)) return controlMessage(rse::i18n::label(L"Choose a unique non-empty name."));
        game.layout().name=check.back().name;
    } else {
        auto profile=editMode==ProfileEdit::Create?rse::defaults(game.id):game.layout();
        if(!rse::addLayout(list,std::move(profile),name))
            return controlMessage(rse::i18n::label(L"Enter a unique name. Each game can have up to 32 profiles."));
        game.current=list.size()-1;
    }
    showControls();
    save();
}

void Dashboard::setupControls() {
    root.FindName(L"TabPage3").as<StackPanel>().RegisterPropertyChangedCallback(UIElement::VisibilityProperty(),[this](auto&&,auto&&){
        if(root.FindName(L"TabPage3").as<StackPanel>().Visibility()!=Visibility::Visible)return;
        if(library.games[selected].external()) return;
        auto rows=root.FindName(L"BindingRows").as<StackPanel>().Children();
        if(rows.Size()) return;
        updatingControls=true;
        try { buildTable(); }
        catch(const hresult_error& e) {
            rows.Clear();
            controlMessage(e.message().c_str());
        }
        updatingControls=false;
    });
    auto action=[this](const wchar_t* key,ProfileEdit mode){
        root.FindName(key).as<Button>().Click([this,mode](auto&&,auto&&){editLayout(mode);});
    };
    action(L"NewLayout",ProfileEdit::Create);
    action(L"CopyLayout",ProfileEdit::Copy);
    action(L"RenameLayout",ProfileEdit::Rename);
    action(L"DeleteLayout",ProfileEdit::Delete);
    root.FindName(L"ApplyLayout").as<Button>().Click([this](auto&&,auto&&){applyLayout();});
    root.FindName(L"CancelLayout").as<Button>().Click([this](auto&&,auto&&){
        root.FindName(L"EditLayout").as<Grid>().Visibility(Visibility::Collapsed);
        controlMessage(L"");
    });
    root.FindName(L"Layouts").as<ComboBox>().SelectionChanged([this](auto&&,auto&&){
        if(loading || updatingControls) return;
        auto& game=library.games[selected];
        auto i=root.FindName(L"Layouts").as<ComboBox>().SelectedIndex();
        if(i<0 || size_t(i)>=game.layouts.size() || size_t(i)==game.current) return;
        game.current=size_t(i);
        showControls();
        save();
    });
    for(auto key:{L"ModernControls",L"PadEnabled",L"WasdArrows"})
        root.FindName(key).as<ToggleSwitch>().Toggled([this,key](auto&&,auto&&){
            if(loading || updatingControls) return;
            auto& p=library.games[selected].layout();
            auto value=root.FindName(key).as<ToggleSwitch>().IsOn();
            if(wcscmp(key,L"PadEnabled")) p.modern=value;
            else p.controller=value;
            showControls();
            save();
        });
    for(auto key:{L"MouseSpeed",L"LookSpeed",L"Deadzone"})
        root.FindName(key).as<Slider>().ValueChanged([this,key](auto&&,auto&&){
            if(loading || updatingControls) return;
            auto& p=library.games[selected].layout();
            auto slider=root.FindName(key).as<Slider>();
            int value=int(slider.Value());
            if(!wcscmp(key,L"MouseSpeed")) {
                p.sensitivity=value;
                root.FindName(L"MouseValue").as<TextBlock>().Text(std::to_wstring(value)+L"%");
            } else {
                bool look=!wcscmp(key,L"LookSpeed");
                (look?p.look:p.deadzone)=value;
                slider.Header(box_value(hstring((look?rse::i18n::label(L"Right stick · "):rse::i18n::label(L"Dead zone · "))+std::to_wstring(value)+L"%")));
            }
            save();
        });
}

void Dashboard::updateDevice() {
    auto& p=library.games[selected].layout();
    if(p.controller && p.modern)
        root.FindName(L"DeviceStatus").as<TextBlock>().Text(rse::padStatus());
}

void Dashboard::showControls() {
    updatingControls=true;
    const auto& game=library.games[selected];
    auto& p=game.layout();
    auto visible=[this](const wchar_t* name,bool show) {
        root.FindName(name).as<FrameworkElement>().Visibility(show?Visibility::Visible:Visibility::Collapsed);
    };
    visible(L"MouseOptions",game.shooter() && p.modern);
    visible(L"LocalPanel",game.external());
    visible(L"LocalControls",game.external());
    visible(L"LocalAdvice",game.external());
    visible(L"WasdArrows",game.external() && !game.steamId);
    root.FindName(L"WasdArrows").as<ToggleSwitch>().IsOn(p.modern);
    visible(L"ControlsPanel",!game.external());
    visible(L"AnalysisSection",game.layer());
    visible(L"NetworkPanel",game.layer());
    visible(L"OptimizeRow",game.layer());
    visible(L"TraceRow",game.layer());
    visible(L"GameSettings",rse::localEmperor(game) || game.layer() || game.shooter());
    visible(L"GraphicsPanel",rse::localEmperor(game) || game.layer() || game.shooter());
    visible(L"EditLayout",false);
    auto expanded=root.FindName(L"TabPage3").as<StackPanel>().Visibility()==Visibility::Visible;
    if(game.external() || !expanded) root.FindName(L"BindingRows").as<StackPanel>().Children().Clear();
    if(game.external()) { updatingControls=false; return; }
    visible(L"DeviceStatus",p.modern && p.controller);
    visible(L"PadOptions",p.modern && p.controller);
    auto profiles=root.FindName(L"Layouts").as<ComboBox>();
    profiles.Items().Clear();
    for(auto& layout:game.layouts) profiles.Items().Append(box_value(hstring(layout.name)));
    profiles.SelectedIndex(int(game.current));
    root.FindName(L"DeleteLayout").as<Button>().IsEnabled(game.layouts.size()>1);
    root.FindName(L"ModernControls").as<ToggleSwitch>().IsOn(p.modern);
    auto pad=root.FindName(L"PadEnabled").as<ToggleSwitch>();
    pad.IsEnabled(p.modern);
    pad.IsOn(p.modern && p.controller);
    root.FindName(L"MouseSpeed").as<Slider>().Value(p.sensitivity);
    root.FindName(L"MouseValue").as<TextBlock>().Text(std::to_wstring(p.sensitivity)+L"%");
    auto look=root.FindName(L"LookSpeed").as<Slider>();
    look.Value(p.look);
    look.Header(box_value(hstring(rse::i18n::label(L"Right stick · ")+std::to_wstring(p.look)+L"%")));
    auto zone=root.FindName(L"Deadzone").as<Slider>();
    zone.Value(p.deadzone);
    zone.Header(box_value(hstring(rse::i18n::label(L"Dead zone · ")+std::to_wstring(p.deadzone)+L"%")));
    root.FindName(L"ControlsSummary").as<TextBlock>().Text(p.name+(p.modern?(p.controller?rse::i18n::label(L"  ·  Keyboard + gamepad"):rse::i18n::label(L"  ·  Keyboard and mouse")):rse::i18n::label(L"  ·  Off")));
    std::wstring note=game.shooter()?rse::i18n::label(L"Mouse / right stick to look."):rse::i18n::label(L"Right stick moves the pointer. F8 pauses camera keys for chat.");
    note+=L" Occupied bindings swap. Keep RSE open. Changes apply on next launch.";
    root.FindName(L"ControlsNote").as<TextBlock>().Text(note);
    controlMessage(L"");
    if(expanded) {
        updateDevice();
        buildTable();
    }
    updatingControls=false;
}
