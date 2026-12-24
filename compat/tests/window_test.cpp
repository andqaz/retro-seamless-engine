/**
 * Проверка WGC и D3D11 на собственном окне с однородным фоном.
 * Сравнивает две точки вывода при split, проверяет фокус и освобождение окна.
 * Требует активного рабочего стола Windows с обычным SDR-выводом.
 */
#define NOMINMAX
#include "../launcher/library.hpp"
#include <winrt/base.h>
#include <cstdio>
#include <dwmapi.h>

namespace {
void pump() {
    MSG msg{};
    while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)) DispatchMessageW(&msg);
    Sleep(12);
}
int pattern() {
    auto window=CreateWindowW(L"STATIC",L"RSE test",WS_POPUP|WS_VISIBLE|SS_NOTIFY,150,150,480,320,
                              nullptr,nullptr,GetModuleHandle(nullptr),nullptr);
    if(!window) return 1;
    SetForegroundWindow(window);
    for(int i=0;i<800 && GetForegroundWindow()!=window;++i) pump();
    if(GetForegroundWindow()!=window) {
        fprintf(stderr,"Test window needs foreground focus on an interactive desktop.\n");
        DestroyWindow(window);
        return 3;
    }
    rse::WindowEnhancer effect;
    effect.start(GetCurrentProcessId(),{30,20,10,80,100,true});
    for(int i=0;i<220 && effect.frames<25;++i) {
        pump();
        auto dc=GetDC(window);
        RECT area{0,0,480,320};
        SetDCBrushColor(dc,RGB(100,100,100));
        FillRect(dc,&area,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
        SetPixel(dc,5,5,RGB(i,0,0));
        ReleaseDC(window,dc);
    }
    DwmFlush();
    auto overlay=FindWindowW(L"STATIC",L"RSE Enhance");
    bool focused=GetForegroundWindow()==window && WindowFromPoint({270,300})==window;
    // В SDR на нейтральном сером текущий проход даёт 105. Проверяем
    // фактический вывод DWM до, во время и после смены фокуса.
    auto checkOutput=[](int x,int y) {
        DwmFlush();
        auto dc=GetDC(nullptr);
        auto memory=CreateCompatibleDC(dc);
        auto bitmap=CreateCompatibleBitmap(dc,241,1);
        auto previous=SelectObject(memory,bitmap);
        bool ok=BitBlt(memory,0,0,241,1,dc,x,y,SRCCOPY|CAPTUREBLT) &&
            abs(int(GetRValue(GetPixel(memory,0,0)))-100)<=2 &&
            abs(int(GetRValue(GetPixel(memory,240,0)))-105)<=2;
        SelectObject(memory,previous);
        DeleteObject(bitmap);
        DeleteDC(memory);
        ReleaseDC(nullptr,dc);
        return ok;
    };
    bool initialOutput=false;
    for(int i=0;i<35 && focused && overlay && IsWindowVisible(overlay);++i) {
        // Продолжаем менять источник, пока DWM выводит первый композит.
        auto source=GetDC(window);
        SetPixel(source,5,5,RGB(240-i,0,0));
        ReleaseDC(window,source);
        pump();
        initialOutput=checkOutput(270,300);
        if(initialOutput)break;
    }
    wprintf(L"%s split=%d focus=%d\n",effect.status().c_str(),initialOutput,focused);
    SetWindowPos(window,nullptr,210,190,0,0,SWP_NOSIZE|SWP_NOZORDER);
    RECT moved{};
    for(int i=0;i<12;++i) {
        pump();
        GetWindowRect(overlay,&moved);
        if(moved.left==210 && moved.top==190) break;
    }
    bool followed=moved.left==210 && moved.top==190 && moved.right==690;
    // Смена фокуса без отправки системных сочетаний в чужие окна.
    auto other=CreateWindowExW(WS_EX_TOOLWINDOW,L"STATIC",L"RSE focus test",WS_POPUP|WS_VISIBLE,
        150,150,100,100,nullptr,nullptr,GetModuleHandle(nullptr),nullptr);
    SetForegroundWindow(other);
    const auto initial=effect.frames.load();
    for(int i=0;i<50;++i) {
        pump();
        auto dc=GetDC(window);
        SetPixel(dc,5,5,RGB(i,100,0));
        ReleaseDC(window,dc);
    }
    bool retained=other && GetForegroundWindow()==other && IsWindowVisible(overlay) &&
        GetWindow(overlay,GW_OWNER)==window && effect.frames>initial && checkOutput(330,340);
    SetForegroundWindow(window);
    DestroyWindow(other);
    auto prior=effect.frames.load();
    for(int i=0;i<150 && effect.frames<prior+5;++i) {
        pump();
        auto dc=GetDC(window);
        SetPixel(dc,5,5,RGB(i,0,0));
        ReleaseDC(window,dc);
    }
    bool resumed=GetForegroundWindow()==window && IsWindowVisible(overlay) && effect.frames>=prior+5 && checkOutput(330,340);
    wprintf(L"focus retained=%d resumed=%d\n",retained,resumed);
    ShowWindow(window,SW_HIDE);
    for(int i=0;i<40 && IsWindow(overlay);++i) pump();
    bool released=overlay && !IsWindow(overlay);
    effect.stop();
    wprintf(L"followed=%d released=%d frames=%u\n",followed,released,effect.frames.load());
    DestroyWindow(window);
    return retained && resumed && focused && followed && released && effect.frames>=15 && initialOutput?0:1;
}
}

int wmain(int argc,wchar_t** argv) try {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    winrt::init_apartment();
    if(argc==1) return pattern();
    GameLibrary library;
    for(unsigned i=0;i<library.games.size();++i) {
        auto& g=library.games[i];
        if(g.id!=argv[1]) continue;
        const bool startup=argc==3 && std::wstring_view(argv[2])==L"--startup";
        const bool fpsTest=argc==3 && std::wstring_view(argv[2])==L"--fps";
        if(fpsTest)g.showFps=true;
        const bool live=startup || fpsTest || (argc==3 && std::wstring_view(argv[2])==L"--profile");
        if(!live) {
        g.windowFilter=g.enhance=true;
        g.split=false;
        if(g.external()) return 2;
        g.resolution=3;
        g.aspect=0;
        g.detail=35;
        g.color=20;
        g.edges=30;
        g.recovery=70;
        g.light=8;
        g.surface=65;
        g.glow=45;
        g.effects=g.id==L"generals" || g.id==L"zero" || g.id==L"doom" || g.id==L"quake3";
        if(argc==3 && std::wstring_view(argv[2])==L"--atmosphere") {
            g.recovery=45;
            g.light=10;
            g.surface=20;
            g.glow=35;
            g.atmosphere=80;
        }
        if(argc==3 && std::wstring_view(argv[2])==L"--geometry") {
            g.detail=g.edges=g.color=g.recovery=g.light=g.surface=g.glow=g.atmosphere=0;
            g.geometry=85;
        }
        }
        if(startup && g.id==L"doom"){g.resolution=0; g.aspect=0;}
        if(live && (g.steamId || !g.windowFilter || !g.enhance)) return 2;
        library.run(i,g.shooter());
        auto start=GetTickCount64();
        unsigned long long elapsed=0;
        const bool strategy=g.id==L"generals" || g.id==L"zero";
        const auto captureSecond=fpsTest?42ULL:live?(strategy?17ULL:8ULL):strategy?31ULL:g.id==L"emperor"?22ULL:g.id==L"dune"?18ULL:10ULL;
        bool requested=false;
        while(library.running() && GetTickCount64()-start<(captureSecond+5)*1000) {
            pump();
            const auto second=(GetTickCount64()-start)/1000;
            if(startup && library.output.frames>4 && library.output.saved<3 &&
               second>=2+library.output.saved*2 && !requested) {
                library.output.requestPair();
                requested=true;
            }
            if(startup && second!=elapsed) requested=false;
            if(fpsTest && second!=elapsed) {
                HWND game=GetForegroundWindow();
                DWORD owner{};
                GetWindowThreadProcessId(game,&owner);
                wchar_t label[64]{};
                GetWindowTextW(FindWindowW(L"RSE.FrameRate",nullptr),label,64);
                wprintf(L"pid=%lu active=%lu badge=%ls\n",library.gamePid(),owner,label);
                fflush(stdout);
            }
            if(!fpsTest && !startup && second>=captureSecond && !requested && library.output.frames>10) {
                library.output.requestPair();
                requested=true;
            }
            if(second==elapsed) continue;
            elapsed=second;
            RECT rect{};
            GetClientRect(GetForegroundWindow(),&rect);
            wprintf(L"%llu s %ld x %ld %s\n",second,rect.right,rect.bottom,library.output.status().c_str());
        }
        wprintf(L"%s %s\n",g.id.c_str(),library.output.status().c_str());
        if(startup && g.id==L"doom"){
            const auto target=g.viewport();
            const int w=int(library.output.width.load()),h=int(library.output.height.load());
            wprintf(L"Captured %d x %d, requested %d x %d\n",w,h,target.width,target.height);
            if(w!=target.width || h!=target.height || library.output.saved<3) return 1;
        }
        if(fpsTest)return library.output.frames>=30?0:1;
        return library.output.frames>=30 && library.output.saved?0:1;
    }
    return 2;
} catch(const winrt::hresult_error& e) {
    fwprintf(stderr,L"Launch failed: %s\n",e.message().c_str());
    return 1;
} catch(const std::exception& e) {
    fprintf(stderr,"Launch failed: %s\n",e.what());
    return 1;
}
