/**
 * Управление обновлениями в окне RSE. Таймер опрашивает фоновую задачу,
 * сохраняя все обращения к WinUI и библиотеке на потоке интерфейса.
 */
#define NOMINMAX
#include <windows.h>
#undef GetCurrentTime
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Microsoft.UI.Xaml.Controls.h>
#include <winrt/Microsoft.UI.Xaml.Controls.Primitives.h>
#include "dashboard.hpp"
#include "localization.hpp"
#include "updates.hpp"
#include <thread>

using namespace winrt;
using namespace Microsoft::UI::Xaml;
using namespace Controls;
using namespace rse::updates;
using rse::i18n::label;

/// Состояние сохраняется независимо от открытия страницы настроек.
struct Dashboard::UpdatePanel {
    DispatcherTimer clock;
    TextBlock status{nullptr};
    Button action{nullptr};
    std::future<Release> pending;
    Release result;
    bool requested{}, downloading{}, restart{}, failed{};
    std::chrono::steady_clock::time_point next{};
    winrt::weak_ref<Window> owner;

    void show() {
        if(!status)return;
        const bool busy=pending.valid();
        const auto button=busy || result.version.empty()?label(L"Check for updates"):
            result.setup.empty()?label(L"Download update"):label(L"Restart and update");
        action.Content(box_value(hstring(button)));
        action.IsEnabled(!busy);
        const auto message=busy?(downloading?label(L"Checking and downloading updates…"):label(L"Checking for updates…")):
            failed?label(L"Update failed. Check your connection and try again."):
            !result.setup.empty()?label(L"Ready to install on exit"):
            !result.version.empty()?label(L"Update available"):
            next.time_since_epoch().count()?label(L"RSE is up to date"):label(L"Current version");
        status.Text(hstring(message)+L" · "+to_hstring(result.version.empty()?current:result.version));
    }

    void begin(bool manual,bool download) {
        if(pending.valid())return;
        next=std::chrono::steady_clock::now()+std::chrono::hours(6);
        requested=manual;
        downloading=download;
        failed=false;
        result={};
        try {
            std::packaged_task<Release()> work([download]{return check(download);});
            pending=work.get_future();
            std::thread(std::move(work)).detach();
        } catch(const std::exception&) {
            pending={};
            failed=true;
        }
        show();
    }

    void poll(bool enabled) {
        if(pending.valid()) {
            if(pending.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return;
            try {
                auto release=pending.get();
                if(requested || enabled)result=std::move(release);
            } catch(const std::exception&) { failed=true; }
            show();
        } else if(enabled && result.setup.empty() && std::chrono::steady_clock::now()>=next)
            begin(false,true);
    }
};

void Dashboard::setupUpdates(Window const& window) {
    updates=std::make_shared<UpdatePanel>();
    updates->owner=make_weak(window);
    updates->clock.Interval(std::chrono::seconds(1));
    updates->clock.Tick([this](auto&&,auto&&){updates->poll(library.autoUpdate);});
    updates->clock.Start();
    window.Closed([this](auto&&,auto&&){
        updates->clock.Stop();
        if(library.active>=0 || preparation.valid() || updates->result.setup.empty() ||
           (!library.autoUpdate && !updates->requested))return;
        try { install(updates->result,updates->restart); }
        catch(const std::exception&) {
            MessageBoxW(nullptr,label(L"Could not start the update."),L"RSE",MB_ICONWARNING);
        }
    });
}

void Dashboard::bindUpdates(FrameworkElement const& page) {
    auto toggle=page.FindName(L"AutoUpdate").as<ToggleSwitch>();
    toggle.IsOn(library.autoUpdate);
    updates->status=page.FindName(L"UpdateStatus").as<TextBlock>();
    updates->action=page.FindName(L"UpdateAction").as<Button>();
    updates->show();
    toggle.Toggled([this](auto&& source,auto&&){
        auto sender=source.template as<ToggleSwitch>();
        if(library.autoUpdate==sender.IsOn())return;
        library.autoUpdate=sender.IsOn();
        try { library.save(); }
        catch(...) {
            library.autoUpdate=!library.autoUpdate;
            sender.IsOn(library.autoUpdate);
            updates->status.Text(label(L"Could not save settings."));
            return;
        }
        if(library.autoUpdate && updates->result.setup.empty())updates->begin(false,true);
        else if(!library.autoUpdate && !updates->requested) {
            updates->result={};
            updates->next={};
            updates->show();
        }
    });
    updates->action.Click([this](auto&&,auto&&){
        if(updates->result.setup.empty()) {
            updates->begin(true,library.autoUpdate || !updates->result.version.empty());
            return;
        }
        if(library.active>=0 || preparation.valid()) {
            updates->status.Text(label(L"Close the game before updating."));
            return;
        }
        updates->restart=true;
        if(auto window=updates->owner.get())window.Close();
    });
}
