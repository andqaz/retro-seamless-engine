/**
 * Проверяет захват и освещение уже запущенной игры через рабочий WindowEnhancer.
 * Принимает PID и папку, записывает одну синхронную пару и частоту вывода.
 */
#include "../launcher/window_enhance.hpp"
#include <iostream>
#include <chrono>
#include <windows.h>

/// Ожидает активного окна до 30 секунд и останавливает тестовый фильтр.
int wmain(int argc,wchar_t** argv) {
    if(argc!=3)return 2;
    rse::WindowEnhancer output;
    const DWORD pid=std::stoul(argv[1]);
    output.start(pid,{12,25,30,24,36,false,argv[2],14,40,80,58,false,1,true});
    for(int i=0;i<300 && output.frames<30;++i)Sleep(100);
    std::wcout<<output.status()<<std::endl;
    if(!output.frames)return 3;
    const auto begin=GetTickCount64();
    const auto initial=output.frames.load();
    // Смена фокуса делает весь интервал непригодным для сравнения.
    while(GetTickCount64()-begin<5000) {
        DWORD active{};
        GetWindowThreadProcessId(GetForegroundWindow(),&active);
        if(active!=pid) {
            std::wcerr<<L"Focus lost"<<std::endl;
            output.stop();
            return 4;
        }
        Sleep(25);
    }
    std::wcout<<L"Foreground filter FPS "<<1000.*(output.frames.load()-initial)/(GetTickCount64()-begin)<<std::endl;
    output.requestPair();
    for(int i=0;i<80 && !output.saved;++i)Sleep(100);

    std::wcout<<output.status()<<std::endl;
    output.stop();
    return output.saved?0:1;
}
