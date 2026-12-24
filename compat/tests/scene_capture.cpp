/**
 * Проверка одного кадра до и после штатного оконного прохода RSE.
 * Работает только с указанным игровым PID, не меняет настройки библиотеки.
 * Передаются PID, каталог вывода, интервал в мс, число пар и необязательный режим реконструкции 0–3.
 */
#define NOMINMAX
#include "../launcher/window_enhance.hpp"
#include <windows.h>
#include <winrt/base.h>
#include <iostream>

/// Пишет ограниченную серию PNG. Возвращает ошибку при отсутствии кадров.
int wmain(int argc,wchar_t** argv) try {
    if(argc!=5 && argc!=6) return 2;
    if(argc==6 && (wcslen(argv[5])!=1 || *argv[5]<L'0' || *argv[5]>L'3'))return 2;
    const int reconstruction=argc==6?*argv[5]-L'0':1;
    winrt::init_apartment();
    auto pid=std::stoul(argv[1]), interval=std::stoul(argv[3]), limit=std::stoul(argv[4]);
    if(interval<250 || interval>10000 || limit<1 || limit>60) return 2;
    winrt::handle game(OpenProcess(SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid));
    if(!game) return 3;
    wchar_t path[32768]{};
    DWORD size=32768;
    winrt::check_bool(QueryFullProcessImageNameW(game.get(),0,path,&size));
    std::wcout<<path<<std::endl;
    rse::WindowEnhancer output;
    output.start(pid,{12,25,30,24,36,false,argv[2],14,40,80,58,false,reconstruction});
    auto start=GetTickCount64(),next=start;
    unsigned frames=0;
    while(WaitForSingleObject(game.get(),40)==WAIT_TIMEOUT && output.saved<limit) {
        auto now=GetTickCount64();
        if(now-start>30000ull+interval*limit || output.saveError) break;
        if(now>=next && output.frames>frames+1) {
            frames=output.frames.load();
            output.requestPair();
            next=now+interval;
        }
    }
    output.stop();
    std::wcout<<output.status()<<L" frames "<<output.frames<<L" pairs "<<output.saved<<std::endl;
    return output.saved?0:1;
} catch(const std::exception& e) {
    std::cerr<<e.what()<<std::endl;
    return 1;
} catch(...) {
    std::cerr<<winrt::to_hresult().value<<std::endl;
    return 1;
}
