/**
 * Формирует упорядоченные группы размеров для WinUI и проверяет профиль
 * перед запуском. Перечисление Win32 не переключает видеорежим Windows.
 */
#define NOMINMAX
#include "native_graphics.hpp"
#include <numeric>
#include <map>
#include <cmath>

namespace rse {
namespace {
bool valve(const Game& game) {
    auto id=game.steamId;
    if(id)return id==10 || id==70 || id==220 || id==280;
    auto file=game.executable.filename();
    return !_wcsicmp(file.c_str(),L"hl2.exe") || !_wcsicmp(file.c_str(),L"hl.exe");
}
bool fits(const Game& game,Extent size,native::Engine engine) {
    if(size.width<640 || size.height<480 || size.width>16384 || size.height>16384)return false;
    if(engine==native::Engine::Emperor)return size.width<=3840 && size.height<=1536;
    if(game.id==L"generals" || game.id==L"zero")return size.width<=3840 && size.height<=2160;
    return true;
}
bool equal(Extent a,Extent b){return a.width==b.width && a.height==b.height;}
}
bool controlsDisplay(const Game& game) {
    return native::identify(game)!=native::Engine::Unknown || game.layer() || game.shooter() || valve(game) || game.steamId==24790;
}
bool controlsMode(const Game& game) {
    return native::identify(game)==native::Engine::Emperor || game.shooter() || valve(game) || game.steamId==24790 || game.id==L"generals" || game.id==L"zero";
}
bool supportsBorderless(const Game& game) {
    return native::identify(game)==native::Engine::Emperor || valve(game) || game.id==L"generals" || game.id==L"zero" || ((game.id==L"doom" || game.id==L"quake" || game.id==L"quake2" || game.id==L"quake3") && game.enhance && game.windowFilter);
}
Extent desktopSize() {
    DEVMODEW dm{};
    dm.dmSize=sizeof(dm);
    if(EnumDisplaySettingsW(nullptr,ENUM_CURRENT_SETTINGS,&dm))
        return {int(dm.dmPelsWidth),int(dm.dmPelsHeight)};
    return {GetSystemMetrics(SM_CXSCREEN),GetSystemMetrics(SM_CYSCREEN)};
}
std::wstring formatOf(Extent size) {
    if(size.width<=0 || size.height<=0)return {};
    const double ratio=double(size.width)/size.height;
    if(ratio>2.30 && ratio<2.41)return L"21:9";
    for(Extent r:std::array<Extent,8>{{{16,9},{16,10},{4,3},{5,4},{3,2},{32,9},{32,10},{9,16}}})
        if(std::abs(ratio-double(r.width)/r.height)<.01)
            return std::to_wstring(r.width)+L":"+std::to_wstring(r.height);
    int d=std::gcd(size.width,size.height);
    return std::to_wstring(size.width/d)+L":"+std::to_wstring(size.height/d);
}
DisplayCatalog displayCatalog(const Game& game) {
    DisplayCatalog result;
    result.current=desktopSize();
    std::map<std::pair<int,int>,bool> sizes;
    const auto engine=native::identify(game);
    auto add=[&](Extent s,bool physical) {
        if(!fits(game,s,engine))return;
        if(game.screenMode!=ScreenMode::Fullscreen &&
           (s.width>result.current.width || s.height>result.current.height))return;
        sizes[{s.width,s.height}]|=physical;
    };
    add(result.current,true);
    DEVMODEW dm{};
    dm.dmSize=sizeof(dm);
    for(DWORD i=0;EnumDisplaySettingsW(nullptr,i,&dm);++i) {
        if(dm.dmBitsPerPel>=24 && !(dm.dmDisplayFlags&DM_INTERLACED))
            add({int(dm.dmPelsWidth),int(dm.dmPelsHeight)},true);
    }
    if(game.screenMode!=ScreenMode::Fullscreen) {
        constexpr Extent windows[]={{640,480},{720,480},{720,540},{800,500},{854,480},{960,540},
            {960,600},{960,720},{1024,576},{1024,640},{1152,648},{1152,864},{1280,768},
            {1280,800},{1360,768},{1366,768},{1400,1050},{1440,900},{1440,1080},{1536,864},
            {1600,1000},{1680,1050},{1728,972},{1920,1440},{2048,1152},{2048,1536},
            {2160,1440},{2304,1296},{2560,1080},{2560,1600},{2880,1620},{3200,1800},
            {3200,2400},{3840,1600},{3840,2400},{5120,1440},{5120,2160},{5120,2880},{7680,4320}};
        for(auto s:windows)add(s,false);
        for(auto s:resolutions)add(s,false);
    }
    for(auto [pair,physical]:sizes) {
        Extent size{pair.first,pair.second};
        result.modes.push_back({size,formatOf(size),physical});
    }
    auto native=formatOf(result.current);
    std::sort(result.modes.begin(),result.modes.end(),[&](const VideoMode& a,const VideoMode& b) {
        if(a.format!=b.format) {
            if(a.format==native || b.format==native)return a.format==native;
            return a.format<b.format;
        }
        return a.size.width!=b.size.width?a.size.width>b.size.width:a.size.height>b.size.height;
    });
    return result;
}
bool availableFullscreen(const Game& game,Extent size) {
    auto catalog=displayCatalog(game);
    return std::any_of(catalog.modes.begin(),catalog.modes.end(),[&](const VideoMode& item) {
        return item.physical && equal(size,item.size);
    });
}
}
