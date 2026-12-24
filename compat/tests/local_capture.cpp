/**
 * Записывает пару одного кадра через штатный фильтр RSE для работающей локальной игры.
 * Сверяет путь процесса с библиотекой и не запускает игру, не отправляет ввод.
 */
#define NOMINMAX
#include "../launcher/library.hpp"
#include <winrt/base.h>
#include <cstdio>

/// Принимает PID и задержку в секундах. Ошибку захвата возвращает ненулевым кодом.
int wmain(int argc,wchar_t** argv) try {
    if(argc!=3 && argc!=4) return 2;
    const bool series=argc==4 && std::wstring_view(argv[3])==L"--series";
    const bool follow=series || (argc==4 && std::wstring_view(argv[3])==L"--follow");
    if(argc==4 && !follow) return 2;
    winrt::init_apartment();
    const auto pid=std::stoul(argv[1]);
    const auto delay=std::stoul(argv[2]);
    if(delay>90) return 2;
    winrt::handle process(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION|SYNCHRONIZE,FALSE,pid));
    if(!process) return 3;
    wchar_t path[32768]{};
    DWORD length=32768;
    if(!QueryFullProcessImageNameW(process.get(),0,path,&length)) return 4;
    GameLibrary library;
    for(unsigned i=0;i<library.games.size();++i) {
        auto& g=library.games[i];
        const auto folder=library.base/L"user-data/compat"/g.id;
        auto relative=std::filesystem::path(path).lexically_relative(folder);
        if(g.steamId) continue;
        if(g.external()) {
            if(_wcsicmp(path,g.executable.c_str())) continue;
        } else if(relative.empty() || relative.native().starts_with(L"..")) continue;
        if(!g.enhance) return 5;
        auto dir=library.comparisons(i);
        wprintf(L"%s\n",dir.c_str());
        auto& output=library.output;
        output.start(pid,{g.detail,g.color,g.edges,g.recovery,g.light,false,dir,g.surface,g.glow,g.atmosphere,g.geometry});
        for(unsigned tick=0;tick<(delay+10)*10 && !output.saved;++tick){
            if(WaitForSingleObject(process.get(),100)!=WAIT_TIMEOUT) break;
            if(tick==delay*10) output.requestPair();
        }
        // Ограниченный набор проб позволяет пропустить начальные ролики.
        if(series) {
            for(int sample=1;sample<6 && WaitForSingleObject(process.get(),18000)==WAIT_TIMEOUT;++sample)
                output.requestPair();
        }
        if(follow && output.saved) WaitForSingleObject(process.get(),INFINITE);
        output.stop();
        printf("Captured frames %u, pairs %u\n",output.frames.load(),output.saved.load());
        return output.saved?0:1;
    }
    return 6;
} catch(...) {
    auto code=winrt::to_hresult();
    fprintf(stderr,"Capture error %08x\n",unsigned(code.value));
    return 1;
}
