/**
 * Преобразование логических действий геймпада в события Windows для активной
 * игры. Колесо получает одиночные импульсы, движение мыши учитывает время кадра.
 */
#pragma once
#include "gamepad.hpp"
#include <algorithm>
#include <chrono>

namespace rse {
/// Отслеживает только нажатия, сгенерированные конкретным игровым сеансом.
class PadOutput {
    const Layout& layout;
    HWND target{};
    std::vector<bool> held;
    double remainderX{},remainderY{};
    using Clock=std::chrono::steady_clock;
    Clock::time_point last{};
    static bool emit(const Binding& row,bool down) {
        INPUT input{};
        const auto& key=row.key;
        if(key.starts_with(L"Mouse") || key.starts_with(L"Wheel")) {
            input.type=INPUT_MOUSE;
            if(key==L"Mouse 1") input.mi.dwFlags=down?MOUSEEVENTF_LEFTDOWN:MOUSEEVENTF_LEFTUP;
            else if(key==L"Mouse 2") input.mi.dwFlags=down?MOUSEEVENTF_RIGHTDOWN:MOUSEEVENTF_RIGHTUP;
            else if(key==L"Mouse 3") input.mi.dwFlags=down?MOUSEEVENTF_MIDDLEDOWN:MOUSEEVENTF_MIDDLEUP;
            else {
                if(!down) return true;
                input.mi.dwFlags=MOUSEEVENTF_WHEEL;
                input.mi.mouseData=key==L"Wheel ↑"?WHEEL_DELTA:DWORD(-WHEEL_DELTA);
            }
        } else {
            int vk=key.size()==1?key[0]:key==L"Space"?VK_SPACE:key==L"Ctrl"?VK_CONTROL:
                key==L"Shift"?VK_SHIFT:key==L"Alt"?VK_MENU:key==L"Tab"?VK_TAB:VK_RETURN;
            bool arrow=true;
            if(row.command=="panUp") vk=VK_UP;
            else if(row.command=="panDown") vk=VK_DOWN;
            else if(row.command=="panLeft") vk=VK_LEFT;
            else if(row.command=="panRight") vk=VK_RIGHT;
            else arrow=false;
            input.type=INPUT_KEYBOARD;
            input.ki.wScan=WORD(MapVirtualKeyW(vk,MAPVK_VK_TO_VSC));
            input.ki.dwFlags=KEYEVENTF_SCANCODE|(arrow?KEYEVENTF_EXTENDEDKEY:0)|(down?0:KEYEVENTF_KEYUP);
        }
        return SendInput(1,&input,sizeof(input))==1;
    }
public:
    /// Схема остаётся неизменной до завершения рабочего потока.
    explicit PadOutput(const Layout& profile):layout(profile),held(profile.rows.size()) {}
    ~PadOutput() { release(); }
    /// Отпускает синтетические нажатия при смене окна или отключении.
    void release() {
        for(size_t i=0;i<held.size();++i) if(held[i]) {
            emit(layout.rows[i],false);
            held[i]=false;
        }
        target=nullptr;
        last={};
        remainderX=remainderY=0;
    }
    /// Направляет события только при совпадении окна игры с активным окном.
    void update(HWND window,const PadFrame& frame) {
        if(window!=target) release();
        if(!window || window!=GetForegroundWindow()) { release(); return; }
        target=window;
        for(size_t i=0;i<held.size();++i) {
            auto& row=layout.rows[i];
            const bool pressed=frame.pressed[row.pad[frame.sony?1:0]];
            if(pressed!=held[i] && emit(row,pressed)) held[i]=pressed;
        }
        auto now=Clock::now();
        auto elapsed=std::chrono::duration<double,std::milli>(now-last).count();
        double delta=last==Clock::time_point{}?0:std::min(32.,elapsed);
        last=now;
        double scale=delta*layout.look*.012;
        remainderX+=frame.x*scale;
        remainderY+=frame.y*scale;
        INPUT mouse{};
        mouse.type=INPUT_MOUSE;
        mouse.mi.dx=LONG(remainderX);
        mouse.mi.dy=LONG(remainderY);
        mouse.mi.dwFlags=MOUSEEVENTF_MOVE;
        if(mouse.mi.dx || mouse.mi.dy) {
            remainderX-=mouse.mi.dx;
            remainderY-=mouse.mi.dy;
            SendInput(1,&mouse,sizeof(mouse));
        }
    }
};
}
