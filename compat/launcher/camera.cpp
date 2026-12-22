/**
 * Режим прокрутки RTS. Регистрирует четыре горячие клавиши только во время
 * фокуса конкретной игры. F8 возвращает оригинальные команды для ввода текста.
 * Не считывает текст, не ставит системных перехватчиков и не меняет раскладку.
 */
#define NOMINMAX
#include <windows.h>
#include <array>
#include <string>
#include "camera.hpp"
#include "pad_output.hpp"

namespace rse {
namespace {
constexpr int toggle=50;

constexpr std::array<int,4> arrows{VK_UP,VK_DOWN,VK_LEFT,VK_RIGHT};

bool owns(HWND window,const std::filesystem::path& exe) {
    DWORD pid{};
    if(!GetWindowThreadProcessId(window,&pid)) return false;
    HANDLE process=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
    if(!process) return false;
    wchar_t path[32768]{};
    DWORD size=DWORD(std::size(path));
    const bool read=QueryFullProcessImageNameW(process,0,path,&size)!=FALSE;
    CloseHandle(process);
    if(!read) return false;
    if(!_wcsicmp(path,exe.lexically_normal().c_str())) return true;
    const std::filesystem::path child(path);
    if(_wcsicmp(child.parent_path().c_str(),exe.parent_path().lexically_normal().c_str())) return false;
    return (!_wcsicmp(exe.filename().c_str(),L"Emperor.exe") && !_wcsicmp(child.filename().c_str(),L"Game.exe")) ||
           (!_wcsicmp(exe.filename().c_str(),L"DUNE2000.EXE") && !_wcsicmp(child.filename().c_str(),L"DUNE2000.DAT"));
}

struct Keys {
    std::array<int,4> letters{};
    HWND target{};
    std::array<bool,4> held{};
    bool active=false;
    bool scanCodes=false;
    void move(int i,bool down) {
        if(held[i]==down) return;
        const auto scan=MapVirtualKeyW(arrows[i],MAPVK_VK_TO_VSC);
        // Внешние гонки часто опрашивают DirectInput вместо сообщений окна.
        if(scanCodes) {
            if(down && GetForegroundWindow()!=target) return;
            INPUT event{};
            event.type=INPUT_KEYBOARD;
            event.ki.wScan=WORD(scan);
            event.ki.dwFlags=KEYEVENTF_EXTENDEDKEY|KEYEVENTF_SCANCODE|(down?0:KEYEVENTF_KEYUP);
            if(SendInput(1,&event,sizeof(event))==1)held[i]=down;
            return;
        }
        LPARAM info=1|(scan<<16)|(1u<<24);
        if(!down) info|=LPARAM(3u<<30);
        if(IsWindow(target)) PostMessageW(target,down?WM_KEYDOWN:WM_KEYUP,arrows[i],info);
        held[i]=down;
    }
    void reset() {
        for(int i=0;i<4;++i) {
            move(i,false);
            UnregisterHotKey(nullptr,i+1);
        }
        active=false;
    }
    void enable() {
        for(int i=0;i<4;++i) {
            if(!RegisterHotKey(nullptr,i+1,MOD_NOREPEAT,letters[i])) {
                reset();
                return;
            }
        }
        active=true;
    }
    void detach() {
        reset();
        UnregisterHotKey(nullptr,toggle);
        target=nullptr;
    }
    ~Keys() { detach(); }
};
}

void Camera::start(const std::filesystem::path& exe,const Layout& layout,bool shooter,bool scanCodes) {
    stop();
    if(layout.controller) initPads();
    worker=std::jthread([exe,layout,shooter,scanCodes](std::stop_token stop){
        Keys keys;
        keys.scanCodes=scanCodes;
        Gamepad controller;
        PadOutput output(layout);
        if(!shooter) for(int i=0;i<4;++i)
            keys.letters[i]=layout.rows[i].key.front();
        HWND previous{};
        bool enabled=true;
        while(!stop.stop_requested()) {
            const HWND current=GetForegroundWindow();
            if(previous!=current) {
                keys.detach();
                output.release();
                previous=current;
                if(current && owns(current,exe)) {
                    keys.target=current;
                    if(!shooter && RegisterHotKey(nullptr,toggle,MOD_NOREPEAT,VK_F8) && enabled) keys.enable();
                }
            }
            MSG msg{};
            while(PeekMessageW(&msg,nullptr,WM_HOTKEY,WM_HOTKEY,PM_REMOVE)) {
                if(!keys.target || GetForegroundWindow()!=keys.target) continue;
                if(msg.wParam==toggle) {
                    enabled=!enabled;
                    if(enabled) keys.enable(); else keys.reset();
                } else if(keys.active && msg.wParam>=1 && msg.wParam<=4) {
                    keys.move(int(msg.wParam)-1,true);
                }
            }
            for(int i=0;i<4;++i) if(keys.held[i] && !(GetAsyncKeyState(keys.letters[i])&0x8000))
                keys.move(i,false);
            if(keys.target && layout.controller) output.update(keys.target,controller.read(layout.deadzone));
            MsgWaitForMultipleObjects(0,nullptr,FALSE,keys.target?6:40,QS_HOTKEY);
        }
    });
}
}
