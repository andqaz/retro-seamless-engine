/**
 * Проверка Steam через настоящий GameLibrary. Явные AppID добавляются только
 * из завершённых установок. Тест запуска не меняет пользовательские настройки
 * фильтра, сохраняет кадр активного окна и оставляет игру под контролем пользователя.
 */
#define NOMINMAX
#include "../launcher/library.hpp"
#include "../launcher/steam_library.hpp"
#include <winrt/base.h>
#include <iostream>
#include <algorithm>

int wmain(int argc,wchar_t** argv) try {
    winrt::init_apartment();
    if(argc<3) return 2;
    GameLibrary lib;
    auto apps=rse::steam::installed();
    if(std::wstring_view(argv[1])==L"check" && std::wstring_view(argv[2])==L"all") {
        unsigned checked=0, missing=0;
        for(const auto& game:lib.games) {
            if(!game.steamId) continue;
            ++checked;
            const bool found=std::any_of(apps.begin(),apps.end(),[&](const auto& app) {
                if(app.appId!=game.steamId) return false;
                std::error_code error;
                return std::filesystem::equivalent(app.folder,game.executable,error) && !error;
            });
            if(!found) ++missing;
            std::cout<<"Steam "<<game.steamId<<(found?" OK":" missing or moved")<<'\n';
        }
        return checked && !missing?0:1;
    }
    if(std::wstring_view(argv[1])==L"import") {
        for(int n=2;n<argc;++n) {
            auto it=std::find_if(apps.begin(),apps.end(),[&](const auto& a){return std::to_wstring(a.appId)==argv[n];});
            if(it==apps.end()) throw std::runtime_error("Incomplete or missing game");
            auto count=lib.games.size();
            auto index=lib.addGame(it->folder,false,it->appId);
            if(index==count) lib.games[index].name=it->title;
            std::cout<<"Steam "<<it->appId<<" index "<<index<<std::endl;
        }
        lib.save();
        return 0;
    }
    if(std::wstring_view(argv[1])!=L"run") return 2;
    for(unsigned i=0;i<lib.games.size();++i) {
        auto& g=lib.games[i];
        if(!g.steamId || std::to_wstring(g.steamId)!=argv[2]) continue;
        g.enhance=g.windowFilter=true;
        g.split=false;
        g.light=8;
        g.recovery=70;
        g.surface=65;
        g.glow=45;
        g.detail=35;
        g.color=20;
        g.edges=30;
        lib.run(i,argc==4 && std::wstring_view(argv[3])==L"--scene");
        auto start=GetTickCount64();
        ULONGLONG first=0;
        unsigned previous=0;
        while(lib.running() && GetTickCount64()-start<90000) {
            auto now=GetTickCount64();
            if(!first && lib.output.frames) first=now;
            if(first && now-first>=15000 && !lib.output.saved && !lib.output.saveError && !previous) {
                lib.output.requestPair();
                previous=lib.output.frames.load();
            }
            if(lib.output.saved || lib.output.saveError) break;
            if(first && now-first>35000) break;
            Sleep(100);
        }
        std::wcout<<lib.output.status()<<L" | before capture "<<previous<<std::endl;
        return lib.output.saved?0:1;
    }
    return 2;
} catch(const winrt::hresult_error& e) {
    std::cerr<<winrt::to_string(e.message())<<std::endl;
    return 1;
} catch(const std::exception& e) {
    std::cerr<<e.what()<<std::endl;
    return 1;
}
