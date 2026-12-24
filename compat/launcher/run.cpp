/**
 * Запуск одной игры через подготовленные Win32-модули. Параметры окружения
 * копируются для дочернего процесса и не меняют глобальную среду Windows.
 */
#define NOMINMAX
#include "library.hpp"
#include "native_graphics.hpp"
#include "graphics_presets.hpp"
#include "gog_quake.hpp"
#include "geometry_job.hpp"
#include "../bsp/cache.hpp"
#include "../bsp/renderer.hpp"
#include "studio_shadow.hpp"
#include "asset_pack.hpp"
#include "localization.hpp"
#include "xray_lighting.hpp"
#include "engines.hpp"
#include "game_changes.hpp"
#include "preparation.hpp"
#include "sage_camera.hpp"
#include "steam_library.hpp"
#include <shlobj.h>
#include <shellapi.h>
#include <fstream>
#include <winrt/base.h>
#include <map>
#include <algorithm>
#include <cmath>
#include "local_emperor.hpp"
#include "updates.hpp"
using namespace winrt;
namespace fs=std::filesystem;

namespace {
/// Определяет движок и для импортированных игр с произвольным ID.
unsigned char localLights(const Game& game) {
    const auto engine=rse::native::identify(game);
    if(game.id==L"generals" || game.id==L"zero" || engine==rse::native::Engine::Generals ||
       engine==rse::native::Engine::Zero)return 2;
    return game.id==L"dune" || game.id==L"emperor" || engine==rse::native::Engine::Emperor;
}
struct CaseLess {
    bool operator()(const std::wstring &a,const std::wstring &b) const {
        return _wcsicmp(a.c_str(),b.c_str())<0;
    }
};
std::vector<wchar_t> environment(const Game &game,const fs::path& modules={},bool nativePose=false,const fs::path& rootPath={},bool nativeWide=false) {
    std::map<std::wstring,std::wstring,CaseLess> table;
    auto block=GetEnvironmentStringsW();
    if(!block) throw_last_error();
    for(auto p=block;*p;p+=wcslen(p)+1) {
        auto split=wcschr(p+1,L'=');
        if(split) table[std::wstring(p,split)]=split+1;
    }
    FreeEnvironmentStringsW(block);
    table[L"__COMPAT_LAYER"]=L"HIGHDPIAWARE";
    // Свернутое SDL-окно не публикует поверхность для Windows Graphics Capture.
    if(game.id==L"cnc" && game.enhance && game.windowFilter)
        table[L"SDL_VIDEO_MINIMIZE_ON_FOCUS_LOSS"]=L"0";
    table[L"RSE_FPS"]=std::to_wstring(game.fps);
    table[L"RSE_HUD43"]=game.optimize?L"1":L"0";
    if(game.id==L"quake3" && game.effects && !game.network.join) table[L"RSE_SOFT_SHADOWS"]=L"1";
    else table.erase(L"RSE_SOFT_SHADOWS");
    table[L"RSE_SHOW_FPS"]=game.showFps?L"1":L"0";
    table[L"RSE_AF"]=std::to_wstring(rse::filters[game.filter]);
    table[L"RSE_MIPS"]=game.smooth?L"1":L"0";
    table[L"RSE_VIEW_WIDTH"]=std::to_wstring(game.viewport().width);
    table[L"RSE_VIEW_HEIGHT"]=std::to_wstring(game.viewport().height);
    const bool internal=game.enhance && !game.windowFilter;
    // Карты материалов обрабатываются на стороне движка даже при захвате окна.
    const bool only=game.quality==rse::Quality::Textures;
    // Рельеф материала включается независимо от экранного усиления резкости.
    const bool scene=localLights(game) && game.enhance && !only && !game.network.join && !game.split;
    table[L"RSE_RTS_LIGHT"]=scene && game.lumen2?std::to_wstring(game.light):L"0";
    table[L"RSE_RTS_MATERIAL"]=scene && game.textureCNN?std::to_wstring(game.geometry):L"0";
    table[L"RSE_TEXTURES_ONLY"]=(game.cleanTextures || localLights(game))?L"1":L"0";
    const bool cnn=game.textureCNN && rse::textureAdapter(game);
    table[L"RSE_SURFACE_CNN"]=cnn?L"1":L"0";
    table[L"RSE_UPSCALE"]=cnn || game.reconstruction?L"1":L"0";
    table[L"RSE_TEXTURE_CACHE"]=game.enhance && (cnn || (game.surface>0 && game.reconstruction)) &&
        !game.split && !game.network.join?L"1":L"0";
    table[L"RSE_DETAIL"]=std::to_wstring(internal?game.detail:0);
    table[L"RSE_COLOR"]=std::to_wstring(internal?game.color:0);
    const bool advanced=internal && game.neuralPass();
    table[L"RSE_EDGES"]=std::to_wstring(advanced?game.edges:0);
    table[L"RSE_RECOVERY"]=std::to_wstring(advanced?game.recovery:0);
    table[L"RSE_LIGHT"]=std::to_wstring(advanced?game.light:0);
    table[L"RSE_SURFACE"]=std::to_wstring(advanced?game.surface:0);
    table[L"RSE_RECONSTRUCTION"]=std::to_wstring(internal?game.reconstruction:0);
    table[L"RSE_GEOMETRY"]=std::to_wstring(advanced?game.geometry:0);
    table[L"RSE_ATMOSPHERE"]=std::to_wstring(advanced?game.atmosphere:0);
    table[L"RSE_GLOW"]=std::to_wstring(advanced?game.glow:0);
    table[L"RSE_SPLIT"]=advanced && game.split?L"1":L"0";
    table.erase(L"RSE_POSE");
    table.erase(L"RSE_DEPTH_LIGHT");
    table.erase(L"RSE_DEPTH_VIEW");
    // Только локальная игра. Разделённое сравнение должно сохранить чистый исходный кадр.
    if(!rootPath.empty() && (game.gogId==1739637082u || game.gogId==1947927225u) &&
       game.enhance && (only || (game.windowFilter && game.lumen2 && game.light>0 && game.geometry>0)) &&
       !game.split && !game.network.join) {
        const auto layer=rse::executableDirectory()/L"modules/x64/kex";
        const auto cache=rootPath/(only?L"user-data/compat/kex-upscale":game.cleanTextures?L"user-data/compat/kex-clean":L"user-data/compat/kex-cache");
        std::error_code ec;
        if(fs::is_regular_file(layer/L"RseKex.dll",ec) && fs::is_regular_file(layer/L"RSE_KEX.json",ec) &&
           fs::is_directory(cache,ec)){
            auto& search=table[table.count(L"VK_LAYER_PATH")?L"VK_LAYER_PATH":L"VK_ADD_LAYER_PATH"];
            search=layer.wstring()+(search.empty()?L"":L";"+search);
            auto& layers=table[L"VK_INSTANCE_LAYERS"];
            layers=std::wstring(L"VK_LAYER_RSE_kex")+(layers.empty()?L"":L";"+layers);
            table[L"RSE_KEX_CACHE"]=cache.wstring();
        }
    }
    // Галерея с разделителем должна сохранять чистый вход слева.
    const bool depth=!localLights(game) && game.enhance && game.windowFilter && game.lumen2 && game.geometry>0 && game.light>0;
    if((depth || (only && cnn)) && !game.split && !game.network.join &&
       !modules.empty() && (game.id==L"quake3" || game.id==L"emperor" ||
       game.id==L"generals" || game.id==L"zero" || game.id==L"quake" || game.id==L"quake2")) {
        // Не заменяем сторонний провайдер SDL. При отсутствии модуля остаётся оконная сеть.
        if(game.id==L"quake" || game.id==L"quake2") {
            const bool iron=game.id==L"quake";
            const auto key=iron?L"SDL_DYNAMIC_API":L"SDL3_DYNAMIC_API";
            const auto adapter=iron?modules.parent_path()/L"x64/rseDepth64.dll":modules/L"rseDepth32.dll";
            if(!table.count(key) && fs::is_regular_file(adapter))table[key]=adapter.wstring();
        }
        if(depth)table[L"RSE_DEPTH_LIGHT"]=L"1";
        table[L"RSE_GEOMETRY"]=std::to_wstring(game.geometry);
        table[L"RSE_LIGHT"]=std::to_wstring(game.light);
    }
    if(nativePose){
        table[L"RSE_POSE"]=L"1";
        table.erase(L"RSE_HARD_SHADOW");
        table.erase(L"RSE_NO_FILM");
    }
    table.erase(L"RSE_CAPTURE");
    table[L"RSE_EMPEROR_CAMERA"]=nativeWide?L"1":L"0";
    table[L"RSE_WIDE"]=game.optimize ? L"1" : L"0";
    table.erase(L"RSE_TRACE");
    if(game.trace) table[L"RSE_TRACE"]=L"1";
    std::vector<wchar_t> data;
    for(auto &[key,val]:table) {
        auto item=key+L"="+val;
        data.insert(data.end(),item.c_str(),item.c_str()+item.size()+1);
    }
    data.push_back(0);
    return data;
}

}

rse::Extent Game::viewport() const {
    auto desktop=rse::desktopSize();
    if(screenMode==rse::ScreenMode::Borderless)return desktop;
    if(displaySize.width && displaySize.height) {
        if(screenMode==rse::ScreenMode::Fullscreen ||
           (displaySize.width<=desktop.width && displaySize.height<=desktop.height))return displaySize;
        return desktop;
    }
    return rse::output(desktop,rse::resolutions[resolution],rse::ratios[aspect],id==L"emperor");
}

void GameLibrary::run(unsigned index,bool showcase,bool skipModels) {
    if(running()) throw hresult_error(E_FAIL,L"A game is already running.");
    rse::refreshPreset(games.at(index));
    Game g=games.at(index);
    const bool separate=rse::localEmperor(g);
    if((separate || g.id==L"emperor") && g.screenMode==rse::ScreenMode::Fullscreen)
        g.screenMode=rse::ScreenMode::Borderless;
    bool nativeWide=false;
    fs::path localFolder;
    if(separate){
        localFolder=rse::emperorData(g,base)/L"emperor";
        if(!rse::detectInstallation(g.executable).ready() || !rse::sameInstallation(localFolder,g.executable) || !fs::is_regular_file(localFolder/L"Game.exe"))
            throw hresult_invalid_argument(L"Source changed. Reopen the profile to check the installation.");
        g.id=L"emperor";
        g.executable.clear();
        g.modelQuality=0;
        const auto view=g.viewport();
        nativeWide=view.width*3>view.height*4 && view.width<=3840 &&
            rse::hasEmperorCamera(localFolder/L"Game.exe");
        g.optimize=!nativeWide;
        rse::refreshPreset(g);
    }
    const bool classic=g.enhance && rse::classic::matches(g);
    fs::path classicDir;
    if(classic){
        classicDir=rse::classic::folder(g,base);
        rse::classic::configure(g);
    }
    if(g.id==L"quake" && g.enhance && g.windowFilter && g.screenMode==rse::ScreenMode::Fullscreen)
        g.screenMode=rse::ScreenMode::Borderless;
    originalMesh=skipModels && g.localModels();
    if(originalMesh)g.modelQuality=0;
    if(g.screenMode==rse::ScreenMode::Fullscreen && !rse::availableFullscreen(g,g.viewport()))
        throw hresult_invalid_argument(L"Display mode unavailable. Select a supported resolution.");
    auto requestedMode=g.screenMode;
    if(requestedMode==rse::ScreenMode::Automatic && rse::supportsBorderless(g) && g.fullscreen(g.viewport()))
        requestedMode=rse::ScreenMode::Borderless;
    auto job=rse::geometry::plan(g,base);
    const auto dir=separate?localFolder:classic?classicDir:g.localModels() && job.level?job.dest:base/L"user-data/compat"/g.id;
    if(job.level && !fs::is_regular_file(job.dest/L"rse-ready.txt"))
        throw hresult_invalid_argument(L"Prepare the model copy before launching.");
    const bool studio=job.gold;
    if(job.gold) {
        rse::geometry::prepareStudio(job,paths.modules,g.lumen2);
        rse::geometry::writeStudioProfile(job,g);
        try {
            rse::assets::apply(job.source,g.officialModels && g.quality!=rse::Quality::Textures);
        } catch(const fs::filesystem_error& e) {
            throw hresult_invalid_argument(hstring(std::wstring(rse::i18n::label(L"Check access to the RSE models folder."))+L" "+e.path1().wstring()+L" ("+std::to_wstring(e.code().value())+L")"));
        }
    }
    if(job.sourceEngine) {
        if(g.steamId) {
            auto apps=rse::steam::installed();
            if(std::none_of(apps.begin(),apps.end(),[&](const auto& entry) {
                return entry.appId==g.steamId && !_wcsicmp(entry.folder.c_str(),g.executable.c_str());
            }))throw hresult_invalid_argument(L"Steam game unavailable. Use Rescan Steam to locate the current installation.");
        }
        auto args=L"-insecure -game \""+job.dest.wstring()+L"\"";
        if(g.effects) {
            // Штатные параметры Source действуют только в отдельном офлайн-моде.
            args+=L" +r_shadows 1 +r_shadowrendertotexture 1 +r_shadowmaxrendered 32"
                  L" +r_dynamic 1 +mat_specular 1 +mat_bumpmap 1 +r_drawmodeldecals 1"
                  L" +r_rootlod 0 +mat_picmip 0 +mat_trilinear 1 +mat_forceaniso ";
            args+=job.level==4?L"16":L"8";
        }
        args+=rse::valveDisplay(g.viewport(),requestedMode);
        auto env=environment(g);
        start(index,job.exe,args,env.data());
        return;
    }
    if(g.steamId && job.level && !job.gold) {
        if(showcase)throw hresult_invalid_argument(L"No recorded scene for this copy.");
        SHELLEXECUTEINFOW info{};
        info.cbSize=sizeof(info);
        info.fMask=SEE_MASK_NOCLOSEPROCESS|SEE_MASK_NOASYNC;
        const auto nativeLight=g.steamId==4500 && g.effects?rse::xray::lighting(job.dest,g.enhance && g.windowFilter):std::wstring{};
        if(!nativeLight.empty())info.lpParameters=nativeLight.c_str();
        info.lpFile=job.exe.c_str();
        info.lpDirectory=job.dest.c_str();
        info.nShow=SW_SHOWNORMAL;
        check_bool(ShellExecuteExW(&info));
        if(!info.hProcess)throw hresult_error(E_FAIL,L"Cannot track the game copy.");
        process=info.hProcess;
        active=int(index);
        sessionMode=L"RSE Geometry · Local copy";
        sessionCapture=g.enhance && g.windowFilter;
        if(sessionCapture)output.start(GetProcessId(process),{g.detail,g.color,g.edges,g.recovery,g.light,g.split,comparisons(index),g.surface,g.glow,g.atmosphere,g.geometry,false,g.reconstruction,g.lumen2,localLights(g)});
        return;
    }
    if(g.external())rse::native::apply(g,g.steamId?g.executable:g.executable.parent_path());
    if(g.steamId) {
        auto size=rse::controlsDisplay(g)?g.viewport():rse::Extent{};
        rse::steam::launch(g.steamId,g.executable,g.captureFrames(),size.width,size.height,g.fps,showcase,studio,g.effects,requestedMode);
        active=int(index);
        sessionMode=studio?L"Steam · Studio OpenGL":L"Steam launch";
        sessionCapture=!studio && g.captureFrames();
        steamStarted=false;
        // При первом запуске Steam может несколько минут устанавливать компоненты игры.
        constexpr ULONGLONG steamInstallTimeout=4*60*1000;
        launchDeadline=GetTickCount64()+steamInstallTimeout;
        return;
    }
    if(g.external()) {
        std::error_code ec;
        if(!fs::is_regular_file(g.executable,ec))
            throw hresult_error(HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND),L"Game not found. Check the executable path.");
        const bool maxPayne=!_wcsicmp(g.executable.filename().c_str(),L"MaxPayne.exe") &&
            fs::is_regular_file(g.executable.parent_path()/L"e2driver/e2_d3d8_driver_mfc.dll");
        auto localEnvironment=environment(g,{},false,base);
        std::wstring options=maxPayne && g.windowFilter && g.enhance?L"-window":L"";
        if(g.enhance && g.windowFilter && requestedMode!=rse::ScreenMode::Fullscreen){
            if(!_wcsicmp(g.executable.filename().c_str(),L"DeusEx.exe"))options=L"-windowed";
            if(!_wcsicmp(g.executable.filename().c_str(),L"Alice.exe"))options=L"+set r_fullscreen 0";
        }
        if(g.gogId)options=rse::gog::quakeOptions(g,showcase);
        if(rse::controlsMode(g))options+=rse::valveDisplay(g.viewport(),requestedMode);
        if(studio)options+=L" -game rse_runtime -insecure -gl +r_shadows 1";
        start(index,job.level?job.exe:g.executable,options,localEnvironment.data());
        return;
    }
    if(g.meshSupport()) {
        const unsigned packs=rse::availablePacks(dir,g.id,g.smoothModels,g.hdTextures,g.worldTextures);
        g.smoothModels=(packs&1)!=0;
        g.hdTextures=(packs&2)!=0;
        g.worldTextures=(packs&4)!=0;
    }
    auto address=showcase?std::wstring{}:rse::net::resolve(g.network);
    const auto [width,height]=g.viewport();
    if(width<640 || height<480) throw hresult_error(E_INVALIDARG,L"Select a larger resolution.");
    const bool native=g.fullscreen({width,height}) && !(g.id==L"quake3" && g.captureFrames());
    const auto w=std::to_wstring(width),h=std::to_wstring(height);
    std::wstring args;
    auto exe=dir/L"game.dat";
    const bool sage=g.id==L"generals" || g.id==L"zero";
    rse::GameChanges changes(dir.parent_path(),g.id);
    rse::native::apply(g,dir);
    rse::deployModules(g.id,paths.modules,dir);
    if(sage) {
        if(g.id==L"zero")exe=dir/L"generalszh.exe";
        rse::sage::configure(dir,g.id==L"zero",g.effects,width,height);
        args=std::wstring(g.screenMode==rse::ScreenMode::Fullscreen?L"":L"-win ")+L"-nologo -xres "+w+L" -yres "+h;
    } else if(g.id==L"emperor") {
        exe=dir/L"Emperor.exe";
        // Размер проверен в native::apply перед записью screenres.ini.
    } else if(g.id==L"quake3") {
        exe=dir/L"quake3.exe";
        double ratio=double(width)/height;
        args=L"+set r_glDriver rsegl +set r_mode -1 +set r_customwidth "+w+L" +set r_customheight "+h+
            L" +set r_customaspect "+std::to_wstring(ratio)+L" +set cg_fov "+
            std::to_wstring(std::atan(.75*ratio)*360/3.141592653589793)+
            L" +set r_fullscreen "+(native?L"1":L"0")+L" +set r_texturebits 32 +set com_introplayed 1 +set com_maxfps 250 +set logfile 0";
        if(!native) args+=L" +set vid_xpos "+std::to_wstring((GetSystemMetrics(SM_CXSCREEN)-width)/2)+
                          L" +set vid_ypos "+std::to_wstring((GetSystemMetrics(SM_CYSCREEN)-height)/2);
        if(g.effects) args+=L" +set r_dynamiclight 1 +set r_fastsky 0 +set r_vertexLight 0";
        if(g.engineQuality!=1) {
            const int bias=g.engineQuality==2?2:g.engineQuality==3?1:0;
            args+=L" +set r_picmip "+std::to_wstring(bias)+L" +set r_lodbias "+std::to_wstring(bias)+
                  L" +set r_subdivisions "+std::to_wstring(4<<bias);
        }
    } else args=rse::engine(g,dir,exe);
    fs::path shadowFolder;
    const auto lighting=rse::bsp::cache(dir,g);
    std::wstring mod;
    if((g.worldTextures || g.hdTextures || g.smoothModels) && g.meshSupport()) {
        if(!showcase && g.network.join)
            throw hresult_invalid_argument(L"Turn off model and texture upgrades before joining a server.");
        mod=rse::packFolder(g.smoothModels,g.hdTextures,g.worldTextures);
    }
    const auto lit=lighting.mount(mod);
    if(!lit.empty() && g.id==L"quake"){
        auto pos=args.find(L"-game id1");
        if(pos!=std::wstring::npos)args.replace(pos,9,L"-game "+lit);
        args+=L" +r_dynamic 1";
    }else if(!lit.empty())mod=lit;
    if(!mod.empty()){
        const bool md3=g.id==L"quake3";
        const auto package=dir/mod;
        if(md3) shadowFolder=package;
        args=(md3?L"+set fs_game ":L"+set game ")+mod+L" "+args;
        if(!md3 && (g.hdTextures || g.worldTextures)) args+=L" +set r_retexturing 1";
    }
    if(g.id==L"quake3" && (showcase || !g.network.join)) {
        // cg_shadows сохраняется движком. Изолируем материал и настройку от baseq3.
        if(g.effects) {
            if(shadowFolder.empty()) {
                shadowFolder=dir/L"rselight";
                args=L"+set fs_game rselight "+args;
            }
            fs::create_directories(shadowFolder/L"scripts");
            fs::copy_file(paths.resources/L"rse_projection.shader",
                          shadowFolder/L"scripts/rse_projection.shader",fs::copy_options::overwrite_existing);
            args+=L" +set cg_shadows 3";
        } else if(!shadowFolder.empty()) {
            args+=L" +set cg_shadows 1";
        }
    }
    args+=rse::controls(g,dir);
    if(showcase) {
        // Одинаковые начальные позиции нужны для повторяемого сравнения эффектов.
        if(g.id==L"doom") args+=L" -warp 1 1 -skill 2";
        else if(g.id==L"quake") args+=L" +map start";
        else if(g.id==L"quake2") args+=L" +map base1";
        else if(g.id==L"quake3") args+=L" +demo four";
        else if(g.id==L"ut99") args=L"DM-Codex.unr?Game=Botpack.DeathMatchPlus?NumBots=2?FragLimit=15 "+args;
        else throw hresult_invalid_argument(L"No test scene for this profile.");
    } else if(g.id==L"quake3") args+=rse::net::quakeArgs(g.network,address);
    if(!showcase) rse::net::configure(g.id,dir,address);
    const bool nativePose=!lit.empty() && rse::bsp::selectRenderer(g.id,paths.modules.parent_path()/L"ports",dir,exe,args);
    if(g.id==L"quake" && lighting.version && !nativePose)
        throw hresult_error(E_FAIL,L"Quake: RSE Ironwail / BSP unavailable. Check the RSE installation and id1 files.");
    auto env=environment(g,paths.modules,nativePose,{},nativeWide);
    changes.commit();
    start(index,exe,args,env.data());
    if(nativePose)sessionMode=L"RSE Lumen 2 · BSP + OpenGL";
}

void GameLibrary::runOriginal(unsigned index) {
    const auto& game=games.at(index);
    if(!game.external() || game.steamId || running())
        throw hresult_invalid_argument(L"Choose a local game and close any running session.");
    start(index,game.executable,L"",nullptr,true);
}

void GameLibrary::start(unsigned index,const fs::path& exe,const std::wstring& args,wchar_t* env,bool original) {
    const auto& g=games.at(index);
    sessionLogOffset=0;
    if(g.layer()) {
        std::error_code error;
        auto length=fs::file_size(exe.parent_path()/L"rse-mode.log",error);
        if(!error) sessionLogOffset=length;
    }
    auto cmd=L"\""+exe.wstring()+L"\" "+args;
    STARTUPINFOW si{};
    si.cb=sizeof(si);
    PROCESS_INFORMATION pi{};
    // Сборка Ironwail от CMake использует консольную подсистему для диагностики.
    DWORD flags=CREATE_UNICODE_ENVIRONMENT;
    if(!original && (g.id==L"quake" || rse::classic::matches(g)))flags|=CREATE_NO_WINDOW;
    if(!CreateProcessW(exe.c_str(),cmd.data(),nullptr,nullptr,FALSE,flags,
                       env,exe.parent_path().c_str(),&si,&pi)){
        const DWORD error=GetLastError();
        if(error!=ERROR_ELEVATION_REQUIRED || !g.external() || g.steamId)throw_hresult(HRESULT_FROM_WIN32(error));
        // Windows показывает штатный запрос UAC только для выбранной пользователем локальной игры.
        SHELLEXECUTEINFOW info{sizeof(SHELLEXECUTEINFOW)};
        const auto folder=exe.parent_path();
        info.fMask=SEE_MASK_NOCLOSEPROCESS|SEE_MASK_NOASYNC;
        info.lpVerb=L"runas";
        info.lpFile=exe.c_str();
        info.lpDirectory=folder.c_str();
        info.lpParameters=args.c_str();
        info.nShow=SW_SHOWNORMAL;
        check_bool(ShellExecuteExW(&info));
        if(!info.hProcess)throw_hresult(E_FAIL);
        pi.hProcess=info.hProcess;
        pi.dwProcessId=GetProcessId(info.hProcess);
    }
    if(pi.hThread)CloseHandle(pi.hThread);
    process=pi.hProcess;
    active=int(index);
    const bool studio=!original && rse::geometry::plan(g,base).gold;
    const bool iron=g.id==L"quake" || rse::classic::matches(g);
    const bool borderlessIron=iron && g.screenMode==rse::ScreenMode::Fullscreen &&
        g.enhance && g.windowFilter && g.quality!=rse::Quality::Textures;
    sessionCapture=!original && !studio && (g.captureFrames() || borderlessIron);
    sessionMode=original?L"Original executable":g.external()?L"Local executable":L"Prepared game";
    if(!original && g.enhance && !g.windowFilter) sessionMode+=L" · Engine effects requested";
    if(studio)sessionMode=L"Studio OpenGL";
    if(!original && rse::geometry::plan(g,base).sourceEngine)
        sessionMode=g.effects?L"Source · DX9 + lighting":L"Source · DX9";
    if(original) return;
    if(sessionCapture) {
        auto view=g.viewport();
        bool borderless=(g.id==L"emperor" || g.id==L"doom" || iron || g.id==L"quake2" || g.id==L"quake3") && (g.fullscreen(view) || g.screenMode==rse::ScreenMode::Borderless);
        output.start(pi.dwProcessId,{g.detail,g.color,g.edges,g.recovery,g.light,g.split,comparisons(index),
                     g.surface,g.glow,g.atmosphere,g.geometry,borderless,g.reconstruction,g.lumen2,localLights(g)});
    }
    if(!g.steamId && g.layout().modern && (!g.shooter() || g.layout().controller))
        camera.start(exe,g.layout(),g.shooter(),g.external());
    if((g.id==L"generals" || g.id==L"zero") && g.optimize) SetProcessAffinityMask(process,3);
    AllowSetForegroundWindow(pi.dwProcessId);
}

// Для Steam проверяем папку установки. У локальных игр с отдельным
// загрузчиком принимаем только известный дочерний EXE из папки профиля.
bool GameLibrary::findGameWindow() {
    const auto& game=games.at(active);
    auto foreground=GetForegroundWindow();
    DWORD frontId{};
    if(foreground)GetWindowThreadProcessId(foreground,&frontId);
    if(process && frontId==GetProcessId(process) && WaitForSingleObject(process,0)==WAIT_TIMEOUT)
        return true;
    auto folder=game.steamId?game.executable:base/L"user-data/compat"/game.id;
    // У Quad Damage штатный Q2Launcher передаёт управление игре из той же папки.
    if(game.gogId==1441704824u)folder=game.executable.parent_path();
    auto job=rse::geometry::plan(game,base);
    if(!originalMesh && (game.steamId || game.id==L"emperor") && job.level && !job.gold && !job.sourceEngine)folder=job.dest;
    const bool local=rse::localEmperor(game);
    if(local)folder=sessionMode==L"Original executable"?game.executable.parent_path():rse::emperorData(game,base)/L"emperor";
    auto prefix=folder.lexically_normal().wstring()+L"\\";
    // Игра может загрузиться за лаунчером. Проверяем путь и принадлежность окна,
    // чтобы не привязать сеанс к клиенту Steam или к окну самого RSE.
    const auto expected=game.steamId?fs::path{}:folder.lexically_normal()/
        (game.gogId==1441704824u?L"quake2.exe":(local || game.id==L"emperor")?L"Game.exe":L"DUNE2000.DAT");
    struct Candidate {
        const std::wstring& prefix;
        const fs::path& expected;
        HANDLE handle{};
        DWORD id{};
    } match{prefix,expected};
    auto inspect=[](HWND window,LPARAM parameter)->BOOL {
        auto& candidate=*reinterpret_cast<Candidate*>(parameter);
        DWORD id{};
        if(!IsWindowVisible(window) || !GetWindowThreadProcessId(window,&id) || id==GetCurrentProcessId())return TRUE;
        wchar_t kind[64]{};
        if(!GetClassNameW(window,kind,64) || !wcscmp(kind,L"#32770"))return TRUE;
        HANDLE child=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION|SYNCHRONIZE,FALSE,id);
        if(!child)return TRUE;
        wchar_t path[32768];
        DWORD length=DWORD(std::size(path));
        if(!QueryFullProcessImageNameW(child,0,path,&length) ||
           _wcsnicmp(path,candidate.prefix.c_str(),candidate.prefix.size()) ||
           (!candidate.expected.empty() && _wcsicmp(candidate.expected.c_str(),path)) ||
           WaitForSingleObject(child,0)!=WAIT_TIMEOUT) {
            CloseHandle(child);
            return TRUE;
        }
        candidate.handle=child;
        candidate.id=id;
        return FALSE;
    };
    auto context=reinterpret_cast<LPARAM>(&match);
    if(foreground)inspect(foreground,context);
    // Загрузчики Westwood могут оставаться живыми за окном игры.
    if(!match.handle && (!expected.empty() || !process || WaitForSingleObject(process,0)!=WAIT_TIMEOUT))
        EnumWindows(inspect,context);
    if(!match.handle)return false;
    const DWORD pid=match.id;
    if(process && pid==GetProcessId(process)){
        CloseHandle(match.handle);
        return true;
    }
    if(process) {
        output.stop();
        CloseHandle(process);
    }
    process=match.handle;
    if(sessionCapture)
        output.start(pid,{game.detail,game.color,game.edges,game.recovery,game.light,game.split,comparisons(unsigned(active)),game.surface,game.glow,game.atmosphere,game.geometry,local && game.screenMode==rse::ScreenMode::Borderless,game.reconstruction,game.lumen2,localLights(game)});
    return true;
}
