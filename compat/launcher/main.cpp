/**
 * Точка входа WinUI 3. Загружает Windows App Runtime и
 * удерживает главное окно и его контроллер на UI-потоке до закрытия.
 */
#define NOMINMAX
#include <windows.h>
#undef GetCurrentTime
#include <winrt/Windows.Foundation.h>
#include <winrt/Microsoft.UI.Xaml.h>
#include <winrt/Microsoft.UI.Xaml.Controls.h>
#include <winrt/Microsoft.UI.Xaml.Markup.h>
#include <winrt/Microsoft.UI.Windowing.h>
#include <winrt/Microsoft.UI.h>
#include <winrt/Windows.Graphics.h>
#ifndef RSE_PORTABLE
#include <MddBootstrap.h>
#endif
#include <microsoft.ui.xaml.window.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Microsoft.UI.Xaml.Media.h>
#include <algorithm>
#include <winrt/Windows.UI.Xaml.Interop.h>
#include <winrt/Microsoft.UI.Xaml.XamlTypeInfo.h>
#include <commctrl.h>

#pragma comment(lib,"comctl32.lib")
#include "dashboard.hpp"
#include "library_instance.hpp"
#ifdef RSE_BENCHMARK
#include "../tests/launcher_probe.hpp"
#endif

using namespace winrt;
using namespace Microsoft::UI::Xaml;
namespace {
rse::LibraryInstance libraryInstance;
int initialWidth=1160;
unsigned previewId{};
bool homeRequested{};
LRESULT CALLBACK bounds(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR) {
    if(msg==WM_GETMINMAXINFO) {
        auto result=DefSubclassProc(hwnd,msg,wp,lp);
        auto m=reinterpret_cast<MINMAXINFO*>(lp);
        auto dpi=GetDpiForWindow(hwnd);
        m->ptMinTrackSize={MulDiv(500,dpi,96),MulDiv(540,dpi,96)};
        return result;
    }
    if(msg==WM_NCDESTROY) RemoveWindowSubclass(hwnd,bounds,id);
    return DefSubclassProc(hwnd,msg,wp,lp);
}
/// Передаёт запросы динамического XAML штатному поставщику метаданных WinUI.
struct App : ApplicationT<App,Markup::IXamlMetadataProvider> {
    XamlTypeInfo::XamlControlsXamlMetaDataProvider metadata;
    Markup::IXamlType GetXamlType(hstring const& name) { return metadata.GetXamlType(name); }
    Markup::IXamlType GetXamlType(Windows::UI::Xaml::Interop::TypeName const& type) { return metadata.GetXamlType(type); }
    com_array<Markup::XmlnsDefinition> GetXmlnsDefinitions() { return metadata.GetXmlnsDefinitions(); }
    Window window{nullptr};
    Dashboard panel;
    void OnLaunched(LaunchActivatedEventArgs const&) try {
        Resources().MergedDictionaries().Append(Controls::XamlControlsResources{});
        window=Window();
        window.Title(L"RSE Compatibility Layer");
        window.SystemBackdrop(Media::MicaBackdrop{});
        window.ExtendsContentIntoTitleBar(true);
        HWND hwnd{};
        check_hresult(window.as<::IWindowNative>()->get_WindowHandle(&hwnd));
        SetWindowSubclass(hwnd,bounds,1,0);
        auto dpi=GetDpiForWindow(hwnd);
        RECT work{};
        check_bool(SystemParametersInfoW(SPI_GETWORKAREA,0,&work,0));
        if(initialWidth==1160 && panel.windowMode()==1) initialWidth=560;
        window.AppWindow().Resize({std::min(MulDiv(initialWidth,dpi,96),int(work.right-work.left)),
                                   std::min(MulDiv(844,dpi,96),int(work.bottom-work.top))});
        panel.setup(window);
#ifdef RSE_BENCHMARK
        probe::start(window);
#else
        window.Activate();
        libraryInstance.publish(hwnd);
        if(homeRequested)panel.showHome();
        if(previewId)panel.previewSteam(previewId);
#endif
        if(initialWidth!=560 && panel.windowMode()==2) ShowWindow(hwnd,SW_MAXIMIZE);
    } catch (hresult_error const& e) {
        MessageBoxW(nullptr,e.message().c_str(),L"RSE launch error",MB_ICONERROR);
        Exit();
    }
};
}
int WINAPI wWinMain(HINSTANCE,HINSTANCE,PWSTR args,int) {
    homeRequested=args && !wcscmp(args,L"--home");
    if(args && !wcscmp(args,L"--compact")) initialWidth=560;
    if(args && !wcscmp(args,L"--preview=70"))previewId=70;
    if(args && !wcscmp(args,L"--preview=10"))previewId=10;
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    try {
#ifndef RSE_BENCHMARK
        if(!libraryInstance.acquire()) return 0;
#endif
#ifdef RSE_PORTABLE
        // Регистрируем локальные классы WinRT до первого обращения к WinUI.
        // Модуль остаётся загружен до завершения процесса.
        if(!LoadLibraryExW(L"Microsoft.WindowsAppRuntime.dll",nullptr,
                           LOAD_LIBRARY_SEARCH_APPLICATION_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32))
            throw hresult_error(HRESULT_FROM_WIN32(GetLastError()),L"Cannot load the local Windows App Runtime.");
#else
        check_hresult(MddBootstrapInitialize(0x00010008,nullptr,{}));
#endif
        init_apartment(apartment_type::single_threaded);
        Application::Start([](auto&&){ make<App>(); });
#ifndef RSE_PORTABLE
        MddBootstrapShutdown();
#endif
        return 0;
    } catch (hresult_error const& e) {
        MessageBoxW(nullptr,e.message().c_str(),L"RSE startup",MB_ICONERROR);
        return 1;
    }
}

