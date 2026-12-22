/**
 * Жизненный цикл собственного окна DirectDraw. Запись времени кадра
 * не пересекает деактивацию. WM_QUIT отправляется только после уничтожения
 * основного окна по запросу закрытия, без остановки чужих процессов.
 */
#pragma once
#include <commctrl.h>
#pragma comment(lib,"comctl32.lib")

namespace rse {
class DisplayEvents {
    HWND owner{};
    bool closing{};
    static LRESULT CALLBACK dispatch(HWND w, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR key,DWORD_PTR data) {
        auto &self=*reinterpret_cast<DisplayEvents *>(data);
        if (msg==WM_ACTIVATEAPP || (msg==WM_SIZE && wp==SIZE_MINIMIZED))
            rse::clock().discontinuity();
        if (msg==WM_CLOSE) self.closing=true;
        if (msg==WM_NCDESTROY) {
            const bool quit=self.closing;
            RemoveWindowSubclass(w,dispatch,key);
            self.owner=nullptr;
            auto result=DefSubclassProc(w,msg,wp,lp);
            if (quit) PostQuitMessage(0);
            return result;
        }
        auto result=DefSubclassProc(w,msg,wp,lp);
        if(msg==WM_CLOSE && IsWindow(w)) self.closing=false;
        return result;
    }
public:
    /// Устанавливает обработчик только на окно своего UI-потока.
    bool attach(HWND w) {
        if(owner==w) return !!owner;
        if (!w || GetWindowThreadProcessId(w,nullptr)!=GetCurrentThreadId()) return false;
        detach();
        if(!SetWindowSubclass(w,dispatch,1,reinterpret_cast<DWORD_PTR>(this))) return false;
        owner=w;
        return true;
    }
    /// Отсоединяет обработчик до освобождения приложения.
    void detach() {
        if(owner) RemoveWindowSubclass(owner,dispatch,1);
        owner=nullptr;
        closing=false;
    }
};
}
