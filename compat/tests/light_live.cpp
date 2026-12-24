/**
 * Проверка вывода штатного профиля Steam с помощью GameLibrary.
 * Запускает встроенную проверочную сцену и запрашивает пары кадров без изменения профиля.
 */
#define NOMINMAX
#include "../launcher/library.hpp"
#include <winrt/base.h>
#include <cstdio>

/// Принимает идентификатор Steam. Оставляет игру открытой после проверки.
int wmain(int argc,wchar_t** argv) try {
    if(argc!=2)return 2;
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    winrt::init_apartment();
    GameLibrary library;
    const unsigned app=std::stoul(argv[1]);
    if(!app)return 2;
    for(unsigned i=0;i<library.games.size();++i) {
        const auto& g=library.games[i];
        if(g.steamId!=app)continue;
        if(!g.enhance || !g.windowFilter || g.split)return 3;
        wprintf(L"%s\n",library.comparisons(i).c_str());
        library.run(i,true);
        auto start=GetTickCount64(),next=start+5500;
        unsigned requests=0;
        while(library.running() && GetTickCount64()-start<26000 && library.output.saved<5) {
            MSG msg{};
            while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE))DispatchMessageW(&msg);
            if(GetTickCount64()>next && library.output.frames>15 && requests==library.output.saved) {
                library.output.requestPair();
                ++requests;
                next=GetTickCount64()+1800;
                wprintf(L"%s\n",library.output.status().c_str());
                fflush(stdout);
            }
            Sleep(25);
        }
        library.output.stop();
        wprintf(L"%s, %u frames, %u pairs\n",library.output.status().c_str(),library.output.frames.load(),library.output.saved.load());
        return library.output.saved?0:1;
    }
    return 2;
} catch(const winrt::hresult_error& e) {
    fwprintf(stderr,L"%s\n",e.message().c_str());
    return 1;
} catch(const std::exception& e) {
    fprintf(stderr,"%s\n",e.what());
    return 1;
}
