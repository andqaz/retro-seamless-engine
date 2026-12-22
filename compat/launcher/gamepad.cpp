/**
 * Унифицированный опрос Xbox и PlayStation через SDL3. Кнопки привязаны
 * к физическим позициям. Нажатие триггера начинается после трети хода.
 */
#define NOMINMAX
#include <windows.h>
#include <SDL3/SDL_gamepad.h>
#include <SDL3/SDL_hints.h>
#include <SDL3/SDL_init.h>
#include <algorithm>
#include <cmath>
#include "gamepad.hpp"

namespace rse {
namespace {
SDL_JoystickID firstPad() {
    int count{};
    auto list=SDL_GetGamepads(&count);
    auto id=count>0?list[0]:0;
    SDL_free(list);
    return id;
}
bool playStation(SDL_GamepadType type) {
    return type==SDL_GAMEPAD_TYPE_PS3 || type==SDL_GAMEPAD_TYPE_PS4 || type==SDL_GAMEPAD_TYPE_PS5;
}
}
bool initPads() {
    if(SDL_WasInit(SDL_INIT_GAMEPAD)) return true;
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS,"1");
    if(!SDL_InitSubSystem(SDL_INIT_GAMEPAD)) return false;
    SDL_SetGamepadEventsEnabled(false);
    SDL_SetJoystickEventsEnabled(false);
    return true;
}

std::wstring padStatus() {
    if(!initPads()) return L"SDL controller initialization failed.";
    SDL_UpdateGamepads();
    auto id=firstPad();
    if(!id) return L"No gamepad detected. Connect an Xbox or DualShock controller.";
    wchar_t label[256]{};
    if(auto name=SDL_GetGamepadNameForID(id))
        MultiByteToWideChar(CP_UTF8,0,name,-1,label,256);
    return std::wstring(playStation(SDL_GetGamepadTypeForID(id))?L"DualShock layout  ·  ":L"Xbox layout  ·  ")+label;
}

Gamepad::~Gamepad() {
    if(handle) SDL_CloseGamepad(handle);
}

PadFrame Gamepad::read(int deadzone) {
    PadFrame frame;
    if(!SDL_WasInit(SDL_INIT_GAMEPAD)) return frame;
    SDL_UpdateGamepads();
    if(handle && !SDL_GamepadConnected(handle)) {
        SDL_CloseGamepad(handle);
        handle=nullptr;
        nextScan=0;
        return frame;
    }
    if(!handle) {
        auto now=GetTickCount64();
        if(now<nextScan) return frame;
        nextScan=now+750;
        if(auto id=firstPad()) handle=SDL_OpenGamepad(id);
        if(!handle) return frame;
    }
    frame.sony=playStation(SDL_GetGamepadType(handle));
    auto axis=[&](SDL_GamepadAxis a){return SDL_GetGamepadAxis(handle,a)/32768.;};
    const double zone=std::clamp(deadzone,5,40)*.01;
    const auto x=axis(SDL_GAMEPAD_AXIS_LEFTX), y=axis(SDL_GAMEPAD_AXIS_LEFTY);
    const double threshold=std::max(zone,.28);
    frame.pressed[Up]=y < -threshold;
    frame.pressed[Down]=y > threshold;
    frame.pressed[Left]=x < -threshold;
    frame.pressed[Right]=x > threshold;
    frame.pressed[LT]=axis(SDL_GAMEPAD_AXIS_LEFT_TRIGGER)>.33;
    frame.pressed[RT]=axis(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER)>.33;
    constexpr SDL_GamepadButton buttons[]={
        SDL_GAMEPAD_BUTTON_SOUTH,SDL_GAMEPAD_BUTTON_EAST,SDL_GAMEPAD_BUTTON_WEST,SDL_GAMEPAD_BUTTON_NORTH,
        SDL_GAMEPAD_BUTTON_LEFT_SHOULDER,SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER,
        SDL_GAMEPAD_BUTTON_INVALID,SDL_GAMEPAD_BUTTON_INVALID,
        SDL_GAMEPAD_BUTTON_LEFT_STICK,SDL_GAMEPAD_BUTTON_RIGHT_STICK,
        SDL_GAMEPAD_BUTTON_DPAD_UP,SDL_GAMEPAD_BUTTON_DPAD_DOWN,SDL_GAMEPAD_BUTTON_DPAD_LEFT,
        SDL_GAMEPAD_BUTTON_DPAD_RIGHT,SDL_GAMEPAD_BUTTON_BACK,SDL_GAMEPAD_BUTTON_START};
    static_assert(std::size(buttons)==Count-South);
    for(int i=South;i<Count;++i) if(buttons[i-South]!=SDL_GAMEPAD_BUTTON_INVALID)
        frame.pressed[i]=SDL_GetGamepadButton(handle,buttons[i-South]);
    double rx=axis(SDL_GAMEPAD_AXIS_RIGHTX), ry=axis(SDL_GAMEPAD_AXIS_RIGHTY);
    double radius=std::hypot(rx,ry);
    if(radius>zone) {
        double magnitude=(std::min(radius,1.)-zone)/(1.-zone);
        double scale=magnitude*(.35+.65*magnitude)/radius;
        frame.x=rx*scale;
        frame.y=ry*scale;
    }
    return frame;
}
}
