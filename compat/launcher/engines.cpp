/**
 * Параметры портативных движков Windows 11. Изменяет настройки только
 * подготовленных копий, использует штатные рендеры и физический размер окна.
 */
#define NOMINMAX
#include "engines.hpp"
#include "native_graphics.hpp"
#include <winrt/base.h>
#include <fstream>
#include <shlobj.h>

namespace rse {
namespace fs=std::filesystem;
namespace {
void unrealVideo(const fs::path& dir,const Game& game,int width,int height) {
    auto ini=dir/L"System/UnrealTournament.ini";
    if(!fs::exists(ini)) throw winrt::hresult_error(E_FAIL,L"Missing UT settings.");
    fs::copy_file(ini,ini.wstring()+L".rse-original",fs::copy_options::skip_existing);
    auto set=[&](LPCWSTR section,LPCWSTR key,std::wstring value){
        winrt::check_bool(WritePrivateProfileStringW(section,key,value.c_str(),ini.c_str()));
    };
    constexpr auto client=L"WinDrv.WindowsClient";
    constexpr auto engine=L"Engine.Engine";
    constexpr auto renderer=L"D3D9Drv.D3D9RenderDevice";
    set(L"FirstRun",L"FirstRun",L"469");
    set(engine,L"GameRenderDevice",renderer);
    set(engine,L"WindowedRenderDevice",renderer);
    set(client,L"StartupFullscreen",game.fullscreen({width,height})?L"True":L"False");
    for(auto key:{L"WindowedViewportX",L"FullscreenViewportX"}) set(client,key,std::to_wstring(width));
    for(auto key:{L"WindowedViewportY",L"FullscreenViewportY"}) set(client,key,std::to_wstring(height));
    set(client,L"UseRawHIDInput",L"True");
    set(renderer,L"FrameRateLimit",std::to_wstring(game.fps));
    set(renderer,L"UseAA",L"True");
    set(renderer,L"NumAASamples",L"4");
    set(renderer,L"MaxAnisotropy",std::to_wstring(filters[game.filter]));
    set(renderer,L"UseTrilinear",game.smooth?L"True":L"False");
    set(renderer,L"DetailTextures",L"True");
    set(renderer,L"ShinySurfaces",L"True");
    set(renderer,L"HighDetailActors",L"True");
    set(renderer,L"Coronas",L"True");
    set(renderer,L"VolumetricLighting",L"True");
}
}

std::wstring engine(const Game& game,const fs::path& dir,fs::path& exe) {
    auto [width,height]=game.viewport();
    const auto w=std::to_wstring(width),h=std::to_wstring(height);
    const auto fps=std::to_wstring(game.fps);
    auto af=std::to_wstring(filters[game.filter]);
    const auto msaa=game.engineQuality==1?std::wstring{}:std::to_wstring(native::samples(game));
    bool full=game.fullscreen({width,height});
    if((game.id==L"quake" || game.id==L"quake2") && game.captureFrames())full=false;
    std::wstring size=(full?L"-fullscreen":L"-window")+std::wstring(L" -width ")+w+L" -height "+h;
    if(game.id==L"doom") {
        exe=dir/L"uzdoom.exe";
        // DWM может перестать предоставлять кадры полноэкранного OpenGL/Vulkan.
        // Для захвата начинаем с окна, затем RSE разворачивает его без рамки.
        if((full || game.screenMode==ScreenMode::Borderless) && game.captureFrames()) {
            full=false;
            size=L"-window";
        }
        // UZDoom хранит размер окна вместе с рамкой отдельно от разрешения рендера.
        if(!full) {
            RECT frame{0,0,width,height};
            winrt::check_bool(AdjustWindowRectExForDpi(&frame,WS_OVERLAPPEDWINDOW,FALSE,0,GetDpiForSystem()));
            size+=L" +win_maximized false +win_w "+std::to_wstring(frame.right-frame.left)+
                  L" +win_h "+std::to_wstring(frame.bottom-frame.top);
        }
        // Вынесенные настройки рендера не должны менять нормальный профиль UZDoom.
        auto config=L"rse.ini";
        if(game.effects) {
            config=L"rse-effects.ini";
            if(fs::exists(dir/L"rse.ini"))
                fs::copy_file(dir/L"rse.ini",dir/config,fs::copy_options::overwrite_existing);
        }
        return std::wstring(L"-iwad DOOM.WAD -config ")+config+L" "+size+L" +vid_fullscreen "+
            (full?L"true":L"false")+L" +cl_capfps 0 +vid_maxfps "+fps+
            L" +gl_texture_filter "+(game.smooth?L"6":L"0")+L" +gl_texture_filter_anisotropic "+af+
            L" +gl_light_shadowmap 1 +autoloadbrightmaps 1 +gl_fogmode 2"+(msaa.empty()?L"":L" +gl_multisample "+msaa)+
            (game.effects?L" +gl_ssao 2 +gl_ssao_strength 0.55 +gl_bloom 1 +gl_shadowmap_quality 2048 +gl_shadowmap_filter 2 +r_actorspriteshadow 1":L"");
    }
    if(game.id==L"quake") {
        exe=dir/L"ironwail.exe";
        // Старый разбор командной строки может обрезать последнюю команду.
        std::ofstream cfg(dir/L"id1/rsevideo.cfg");
        cfg<<"host_maxfps "<<game.fps<<"\nfov_adapt 1\ngl_texture_anisotropy "<<filters[game.filter]
           <<"\ngl_texturemode "<<(game.smooth?"GL_LINEAR_MIPMAP_LINEAR":"GL_NEAREST_MIPMAP_LINEAR")
           <<"\nr_wateralpha 0.65\nr_lerpmove 1\nr_lerpmodels 1\n";
        if(!msaa.empty())cfg<<"vid_fsaa "<<native::samples(game)<<"\n";
        cfg<<"vid_restart\n";
        cfg.close();
        if(!cfg) throw winrt::hresult_error(E_FAIL,L"Cannot write Ironwail settings.");
        return size+L" -game id1 +exec rsevideo.cfg";
    }
    if(game.id==L"quake2") {
        exe=dir/L"yquake2.exe";
        return L"-portable +set vid_renderer gl3 +set r_mode -1 +set r_customwidth "+w+
            L" +set r_customheight "+h+L" +set vid_fullscreen "+(full?L"1":L"0")+
            L" +set vid_maxfps "+fps+L" +set r_anisotropic "+af+(msaa.empty()?L"":L" +set r_msaa_samples "+msaa)+L" +set gl_texturemode "+
            (game.smooth?L"GL_LINEAR_MIPMAP_LINEAR":L"GL_LINEAR_MIPMAP_NEAREST")+L" +set r_shadows 1 +set horplus 1";
    }
    if(game.id==L"ut99") {
        exe=dir/L"System/UnrealTournament.exe";
        unrealVideo(dir,game,width,height);
        return L"-nohomedir -nosplash";
    }
    if(game.id==L"dune") {
        exe=dir/L"DUNE2000.EXE";
        auto ini=dir/L"ddraw.ini";
        auto set=[&](LPCWSTR key,LPCWSTR value){
            winrt::check_bool(WritePrivateProfileStringW(L"ddraw",key,value,ini.c_str()));
        };
        set(L"maintas",L"true");
        set(L"windowed",L"true");
        set(L"fullscreen",game.screenMode==ScreenMode::Windowed?L"false":L"true");
        set(L"renderer",L"opengl");
        set(L"adjmouse",L"true");
        set(L"maxgameticks",L"30");
        return {};
    }
    if(game.id==L"cnc") { exe=dir/L"vanillatd.exe"; return {}; }
    throw winrt::hresult_error(E_INVALIDARG,L"Unknown game profile.");
}
}
