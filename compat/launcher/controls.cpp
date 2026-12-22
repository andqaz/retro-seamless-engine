/**
 * Нативные привязки WASD, мыши и оружия. Каждый движок получает собственный
 * синтаксис команд, а пользовательские autoexec и игровые данные не заменяются.
 */
#define NOMINMAX
#include "engines.hpp"
#include <winrt/base.h>
#include <fstream>
#include <algorithm>
#include <sstream>

namespace rse {
namespace fs=std::filesystem;
namespace {
std::wstring engineKey(const std::wstring& key,bool unreal) {
    if(key==L"Mouse 1") return unreal?L"LeftMouse":L"MOUSE1";
    if(key==L"Mouse 2") return unreal?L"RightMouse":L"MOUSE2";
    if(key==L"Mouse 3") return unreal?L"MiddleMouse":L"MOUSE3";
    if(key==L"Wheel ↑") return unreal?L"MouseWheelUp":L"MWHEELUP";
    if(key==L"Wheel ↓") return unreal?L"MouseWheelDown":L"MWHEELDOWN";
    if(unreal) return key;
    if(key.size()==1 && key[0]>=L'A' && key[0]<=L'Z') return std::wstring(1,wchar_t(key[0]+32));
    if(key==L"Ctrl") return L"CTRL";
    if(key==L"Shift") return L"SHIFT";
    if(key==L"Space") return L"SPACE";
    if(key==L"Enter") return L"ENTER";
    if(key==L"Tab") return L"TAB";
    return key;
}

// Сбрасываем только ранее управляемые кнопки. Игровые конфиги часто
// сохраняют назначения после закрытия и оставляют дубли при смене схемы.
std::vector<std::wstring> obsolete(const Game& game,const fs::path& file) {
    auto base=defaults(game.id);
    std::vector<std::wstring> old;
    std::ifstream input(file);
    for(std::string line;old.size()<base.rows.size() && std::getline(input,line);) {
        auto options=keys(base.rows[old.size()]);
        auto match=std::find_if(options.begin(),options.end(),[&](auto& key){return winrt::to_string(key)==line;});
        if(match==options.end()) break;
        old.push_back(*match);
    }
    if(old.empty()) for(auto& row:base.rows) old.push_back(row.key);
    for(auto& row:game.layout().rows) std::erase(old,row.key);
    return old;
}
void unreal(const fs::path& dir,const Layout& layout,const std::vector<std::wstring>& old) {
    int speed=layout.sensitivity;
    auto path=dir/L"System/User.ini";
    if(!fs::exists(path)) throw winrt::hresult_error(E_FAIL,L"Missing UT User.ini");
    fs::copy_file(path,dir/L"System/User.rse-original.ini",fs::copy_options::skip_existing);
    auto set=[&](LPCWSTR section,LPCWSTR key,LPCWSTR value){
        winrt::check_bool(WritePrivateProfileStringW(section,key,value,path.c_str()));
    };
    for(auto& key:old) set(L"Engine.Input",engineKey(key,true).c_str(),L"");
    for(auto& row:layout.rows)
        set(L"Engine.Input",engineKey(row.key,true).c_str(),winrt::to_hstring(row.command).c_str());
    set(L"Engine.Input",L"MouseX",L"Axis aMouseX Speed=6.0");
    set(L"Engine.Input",L"MouseY",L"Axis aMouseY Speed=6.0");
    set(L"Engine.PlayerPawn",L"bAlwaysMouseLook",L"True");
    set(L"Engine.PlayerPawn",L"bInvertMouse",L"False");
    set(L"Engine.PlayerPawn",L"bAlwaysRun",L"True");
    set(L"Engine.PlayerPawn",L"bNoMouseSmoothing",L"True");
    set(L"Engine.PlayerPawn",L"MouseSensitivity",std::to_wstring(speed*.03).c_str());
}
}

std::wstring controls(const Game& game,const fs::path& dir) {
    if(!game.layout().modern || !game.shooter()) return {};
    auto last=dir/L"rse-keys.txt";
    auto old=obsolete(game,last);
    auto record=[&] {
        std::ofstream stream(last);
        for(auto& row:game.layout().rows) stream<<winrt::to_string(row.key)<<'\n';
        stream.close();
        if(!stream) throw winrt::hresult_error(E_FAIL,L"Cannot record control keys.");
    };
    if(game.id==L"ut99") {
        unreal(dir,game.layout(),old);
        record();
        return {};
    }
    const bool doom=game.id==L"doom", q1=game.id==L"quake", q2=game.id==L"quake2";
    auto folder=dir/(doom?L"":q1?L"id1":q2?L"baseq2":L"baseq3");
    auto cfg=folder/L"rseinput.cfg";
    auto original=folder/(doom?L"rse.ini":q1?L"ironwail.cfg":q2?L"config.cfg":L"q3config.cfg");
    if(fs::exists(original)) fs::copy_file(original,original.wstring()+L".rse-original",fs::copy_options::skip_existing);
    std::ostringstream out;
    for(auto& key:old) out<<"unbind "<<winrt::to_string(engineKey(key,false))<<"\n";
    for(auto& row:game.layout().rows)
        out<<"bind "<<winrt::to_string(engineKey(row.key,false))<<" \""<<row.command<<"\"\n";
    if(game.layout().controller) {
        if(doom) out<<"use_joystick 0\n";
        else if(q1) out<<"joy_enable 0\n";
        else if(q2) out<<"set joy_enable 0\n";
        else out<<"set in_joystick 0\n";
    }
    const double factor=game.layout().sensitivity/100.;
    if(doom) out<<"freelook 1\ncl_run 1\ninvertmouse 0\nm_sensitivity_x "<<2*factor<<"\nm_sensitivity_y "<<2*factor<<"\n";
    else if(q1) out<<"cl_alwaysrun 1\nfreelook 1\nlookstrafe 0\nm_pitch 0.022\nsensitivity "<<3*factor<<"\n+mlook\n";
    else {
        out<<"set cl_run 1\nset m_filter 0\nset m_pitch 0.022\nset sensitivity "<<3*factor<<"\n";
        if(!q2) out<<"set cl_freelook 1\nset cl_mouseAccel 0\n";
        else out<<"set freelook 1\nset lookstrafe 0\n";
    }
    std::ofstream file(cfg);
    file<<out.str();
    file.close();
    if(!file) throw winrt::hresult_error(E_FAIL,L"Cannot save keyboard profile.");
    record();
    return L" +exec rseinput.cfg";
}
}
