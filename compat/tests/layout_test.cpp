/**
 * Проверка обмена ячеек, сохранения схем и ввода от виртуальных
 * контроллеров SDL. Окно игры и физические устройства не требуются.
 */
#define NOMINMAX
#include "../launcher/profile_json.hpp"
#include "../launcher/gamepad.hpp"
#include <SDL3/SDL_gamepad.h>
#include <SDL3/SDL_init.h>
#include <iostream>
#include <stdexcept>

namespace {
void check(bool value,const char* error) {
    if(!value) throw std::runtime_error(error);
}
void layouts() {
    Game game{L"doom",L"DOOM",L"UZDoom",L""};
    check(rse::addLayout(game.layouts,game.layout(),L"  Player two  "),"duplicate");
    check(!rse::addLayout(game.layouts,game.layout(),L"player two"),"name collision");
    game.current=1;
    auto& profile=game.layout();
    profile.controller=true;
    profile.deadzone=25;
    check(rse::assign(profile,0,0,'A'-'A'),"key");
    check(profile.rows[0].key==L"A" && profile.rows[2].key==L"W","swapped");
    check(rse::assign(profile,4,2,rse::South),"button");
    check(profile.rows[4].pad[0]==rse::RT && profile.rows[4].pad[1]==rse::South &&
          profile.rows[6].pad[1]==rse::RT,"independent gamepads");
    check(!rse::assign(profile,2,0,999),"bad key");
    winrt::Windows::Data::Json::JsonObject json;
    rse::saveLayouts(game,json);
    Game copy{L"doom",L"DOOM",L"UZDoom",L""};
    rse::loadLayouts(copy,winrt::Windows::Data::Json::JsonObject::Parse(json.Stringify()));
    check(copy.current==1 && copy.layouts.size()==2 && copy.layout().deadzone==25 &&
          copy.layout().rows[0].key==L"A" && copy.layouts.front().rows[0].key==L"W" &&
          copy.layout().rows[4].pad[1]==rse::South,"saved profile");
    std::puts("Profiles: clone, swap, collision, JSON round trip passed");
}

void controller(bool sony) {
    SDL_VirtualJoystickDesc desc{};
    SDL_INIT_INTERFACE(&desc);
    desc.type=SDL_JOYSTICK_TYPE_GAMEPAD;
    desc.vendor_id=sony?0x054c:0x045e;
    desc.product_id=sony?0x09cc:0x02ea;
    desc.name=sony?"Wireless Controller":"Xbox One Controller";
    desc.naxes=SDL_GAMEPAD_AXIS_COUNT;
    desc.nbuttons=SDL_GAMEPAD_BUTTON_COUNT;
    auto id=SDL_AttachVirtualJoystick(&desc);
    auto joy=SDL_OpenJoystick(id);
    check(id && joy,"attach");
    rse::Gamepad pad;
    pad.read(18);
    SDL_SetJoystickVirtualButton(joy,SDL_GAMEPAD_BUTTON_SOUTH,true);
    SDL_SetJoystickVirtualAxis(joy,SDL_GAMEPAD_AXIS_LEFTY,-31000);
    SDL_SetJoystickVirtualAxis(joy,SDL_GAMEPAD_AXIS_RIGHTX,500);
    SDL_SetJoystickVirtualAxis(joy,SDL_GAMEPAD_AXIS_RIGHT_TRIGGER,32000);
    auto state=pad.read(18);
    std::printf("SDL %s: sony=%d A/Cross=%d up=%d RT=%d x=%.3f\n",desc.name,state.sony,
                state.pressed[rse::South],state.pressed[rse::Up],state.pressed[rse::RT],state.x);
    check(state.sony==sony && state.pressed[rse::South] && state.pressed[rse::Up] &&
          state.pressed[rse::RT] && state.x==0,"pad mapping");
    SDL_SetJoystickVirtualButton(joy,SDL_GAMEPAD_BUTTON_SOUTH,false);
    SDL_SetJoystickVirtualAxis(joy,SDL_GAMEPAD_AXIS_RIGHTX,32767);
    state=pad.read(18);
    check(!state.pressed[rse::South] && state.x>.99,"release and look");
    SDL_CloseJoystick(joy);
    check(SDL_DetachVirtualJoystick(id),"detach");
    state=pad.read(18);
    check(!state.pressed[rse::Up] && !state.pressed[rse::RT] && state.x==0,"disconnect");
}
}

int main() try {
    winrt::init_apartment();
    layouts();
    check(rse::initPads(),"init");
    controller(false);
    controller(true);
    SDL_Quit();
    std::puts("Controller checks passed");
} catch(const std::exception& e) {
    std::cerr<<e.what()<<" / "<<SDL_GetError()<<"\n";
    return 1;
}
