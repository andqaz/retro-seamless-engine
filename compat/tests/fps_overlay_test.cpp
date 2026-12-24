/**
 * Проверка счётчика на тестовом окне Windows. Сопоставляет текст индикатора
 * с количеством завершённых кадров и проверяет исчезновение при остановке.
 */
#define NOMINMAX
#include "../launcher/window_enhance.hpp"
#include "../launcher/fps_overlay.hpp"
#include "../frame_clock.hpp"
#include <cstdio>

namespace {
struct Result {HWND target; int fps{}; bool capture{};};
BOOL CALLBACK inspect(HWND window,LPARAM context) {
    auto& result=*reinterpret_cast<Result*>(context);
    DWORD pid{};
    GetWindowThreadProcessId(window,&pid);
    wchar_t kind[64]{};
    if(pid!=GetCurrentProcessId() || !GetClassNameW(window,kind,64) ||
       wcscmp(kind,L"RSE.FrameRate") || !IsWindowVisible(window))return TRUE;
    wchar_t text[96]{};
    GetWindowTextW(window,text,96);
    if(!wcsstr(text,L" FPS"))return TRUE;
    result.fps=_wtoi(text);
    result.capture=wcsstr(text,L"CAP")!=nullptr;
    return FALSE;
}
}

int main() {
    SetEnvironmentVariableW(L"RSE_SHOW_FPS",L"1");
    SetEnvironmentVariableW(L"RSE_FPS",L"30");
    auto w=CreateWindowW(L"STATIC",L"RSE FPS test",WS_POPUP|WS_VISIBLE,160,150,480,320,
                         nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    if(!w)return 1;
    ShowWindow(w,SW_SHOW);
    SetForegroundWindow(w);
    rse::WindowEnhancer output;
    rse::FpsOverlay overlay;
    overlay.follow(GetCurrentProcessId(),output,true);
    auto sample=[&](unsigned interval) {
        auto start=GetTickCount64();
        while(GetTickCount64()-start<2400) {
            MSG msg{};
            while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE))DispatchMessageW(&msg);
            ++output.frames;
            Sleep(interval);
        }
        Result result{w};
        EnumWindows(inspect,reinterpret_cast<LPARAM>(&result));
        printf("fps=%d capture=%d focus=%d\n",result.fps,result.capture,GetForegroundWindow()==w);
        return result;
    };
    auto fallback=sample(32);
    overlay.stop();
    overlay.follow(GetCurrentProcessId(),output,false);
    auto begin=GetTickCount64();
    while(GetTickCount64()-begin<3000) {
        MSG message{};
        while(PeekMessageW(&message,nullptr,0,0,PM_REMOVE))DispatchMessageW(&message);
        SetWindowTextW(w,std::to_wstring(GetTickCount64()).c_str());
        Sleep(28);
    }
    Result capture{w};
    EnumWindows(inspect,reinterpret_cast<LPARAM>(&capture));
    printf("independent capture=%d fps=%d\n",capture.capture,capture.fps);
    rse::FrameClock clock;
    auto start=GetTickCount64();
    while(GetTickCount64()-start<2600) {
        MSG msg{};
        while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE))DispatchMessageW(&msg);
        clock.wait();
        clock.finish();
    }
    Result direct{w};
    EnumWindows(inspect,reinterpret_cast<LPARAM>(&direct));
    printf("fps=%d capture=%d focus=%d\n",direct.fps,direct.capture,GetForegroundWindow()==w);
    overlay.stop();
    Result stopped{w};
    EnumWindows(inspect,reinterpret_cast<LPARAM>(&stopped));
    bool ok=capture.capture && capture.fps>0 && fallback.fps>0 && fallback.capture && direct.fps>=26 && direct.fps<=32 &&
            !direct.capture && !stopped.fps && GetForegroundWindow()==w;
    DestroyWindow(w);
    return ok?0:1;
}
