/**
 * Проверка оконного пути RSE на запущенной игре. Снимает цвет на входе
 * и выход того же вызова GPU через штатный FramePair, не управляет игрой.
 * Принимает идентификатор процесса и отдельный каталог для проверочных кадров.
 */
#define NOMINMAX
#include <windows.h>
#include <winrt/base.h>
#include "../launcher/window_enhance.hpp"
#include <iostream>

/// Возвращает 0 после записи пары, 1 при тайм-ауте, 2 при неверных аргументах.
int wmain(int argc,wchar_t** argv) {
    const bool motion=argc==4 && std::wstring_view(argv[3])==L"--motion";
    if(argc!=3 && !motion)return 2;
    wchar_t* end{};
    auto pid=wcstoul(argv[1],&end,10);
    if(!pid || *end)return 2;
    winrt::init_apartment();
    std::filesystem::create_directories(argv[2]);
    rse::WindowEnhancer pass;
    pass.start(pid,{12,25,30,24,36,false,argv[2],14,40,80,58,false,motion?2:1});
    auto begin=GetTickCount64();
    bool requested=false;
    while(!pass.saved && GetTickCount64()-begin<35000) {
        if(!requested && pass.frames>45 && GetTickCount64()-begin>6200) {
            pass.requestPair();
            requested=true;
        }
        Sleep(30);
    }
    std::wcout<<pass.status()<<L" saved="<<pass.saved.load()<<std::endl;
    pass.stop();
    return pass.saved && pass.neural?0:1;
}
