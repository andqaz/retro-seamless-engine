/**
 * Контрольный запуск без игр по умолчанию. Проверяет раскладки во временном
 * каталоге. Явный параметр --prepare создаёт настройки в копии выбранного
 * движка и печатает аргументы для ручной проверки, не запуская процесс.
 */
#define NOMINMAX
#include "../launcher/engines.hpp"
#include "../launcher/graphics_presets.hpp"
#include "../launcher/steam_library.hpp"
#include "../launcher/xray_lighting.hpp"
#include "../launcher/sage_camera.hpp"
#include <winrt/base.h>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <psapi.h>
#pragma comment(lib,"psapi.lib")

namespace fs=std::filesystem;
namespace {
void require(bool condition,const char* error) {
    if(!condition) throw std::runtime_error(error);
}
void verify(const Game& g,const fs::path& dir) {
    auto folder=dir/(g.id==L"ut99"?L"System":g.id==L"quake"?L"id1":g.id==L"quake2"?L"baseq2":g.id==L"quake3"?L"baseq3":L"");
    fs::create_directories(folder);
    auto file=folder/(g.id==L"ut99"?L"User.ini":L"rseinput.cfg");
    if(g.id==L"ut99") std::ofstream(file)<<"[Engine.Input]\nW=\nS=\nA=\nD=\nF12=Shot\n";
    Game custom=g;
    custom.layout().modern=false;
    require(rse::controls(custom,dir).empty(),"disabled");
    auto args=rse::controls(g,dir);
    if(!g.shooter()) {
        require(args.empty(),"strategy");
        return;
    }
    std::ifstream in(file);
    std::string data{std::istreambuf_iterator<char>(in),{}};
    if(g.id==L"ut99") {
        for(auto key:{"W=MoveForward","A=StrafeLeft","S=MoveBackward","D=StrafeRight",
                      "MouseX=Axis","MouseY=Axis","F12=Shot","bAlwaysMouseLook=True"})
            require(data.find(key)!=std::string::npos,key);
    } else {
        require(args==L" +exec rseinput.cfg","exec");
        for(auto key:{"bind w \"+forward\"","bind a \"+moveleft\"","bind s \"+back\"",
                      "bind d \"+moveright\"","bind MOUSE1 \"+attack\"","MWHEELUP","MWHEELDOWN","freelook 1"})
            require(data.find(key)!=std::string::npos,key);
    }
    in.close();
    custom.layout().modern=true;
    require(rse::assign(custom.layout(),0,0,'T'-'A'),"custom forward");
    rse::controls(custom,dir);
    std::ifstream changed(file);
    std::string actual{std::istreambuf_iterator<char>(changed),{}};
    if(g.id==L"ut99")
        require(actual.find("T=MoveForward")!=std::string::npos &&
                actual.find("W=MoveForward")==std::string::npos,"UT reassignment");
    else
        require(actual.find("unbind w")!=std::string::npos &&
                actual.find("bind t \"+forward\"")!=std::string::npos,"CFG reassignment");
}
}
int wmain(int argc,wchar_t** argv) try {
    if(fs::path(argv[0]).filename()==L"Local game.exe") {
        if(argc!=1 || fs::current_path()!=fs::path(argv[0]).parent_path()) return 2;
        std::ofstream("launched.txt")<<"ok";
        return 0;
    }
    winrt::init_apartment();
    GameLibrary library;
    if(argc==3 && !wcscmp(argv[1],L"--prepare")) {
        for(auto game:library.games) if(game.id==argv[2] && (!game.layer() || game.id==L"quake3")) {
            auto folder=library.base/L"user-data/compat"/game.id;
            if(game.id==L"quake3") { std::wcout<<rse::controls(game,folder)<<L'\n'; return 0; }
            fs::path exe;
            game.resolution=3;
            auto args=rse::engine(game,folder,exe)+rse::controls(game,folder);
            require(fs::exists(exe),"missing executable");
            std::wcout<<args<<L'\n';
            return 0;
        }
        return 2;
    }
    for(auto item:library.games) {
        const auto fps=item.fps, resolution=item.resolution, aspect=item.aspect;
        item.quality=rse::Quality::Custom;
        item.detail=63;
        item.network.join=false;
        rse::applyQuality(item,rse::Quality::Original);
        require(!item.enhance && !item.smoothModels && !item.worldTextures && !item.hdTextures && !item.filter,"Original preset");
        rse::applyQuality(item,rse::Quality::Balanced);
        require(item.enhance && !item.worldTextures && !item.smoothModels,"Balanced preset");
        rse::applyQuality(item,rse::Quality::High);
        require(item.worldTextures==item.meshSupport() && !item.smoothModels,"High preset");
        rse::applyQuality(item,rse::Quality::Maximum);
        require(item.worldTextures==item.meshSupport() && item.smoothModels==item.meshSupport(),"Maximum preset");
        rse::applyQuality(item,rse::Quality::Custom);
        require(item.detail==63 && item.fps==fps && item.resolution==resolution && item.aspect==aspect,"Custom recovery");
        item.network.join=true;
        rse::applyQuality(item,rse::Quality::Maximum);
        require(!item.worldTextures && !item.smoothModels && !item.hdTextures,"Direct join profile");
        item.color=49;
        rse::trackQuality(item);
        require(item.quality==rse::Quality::Custom,"Editing switches to custom");
    }
    auto temp=fs::absolute(L"input-test-"+std::to_wstring(GetCurrentProcessId()));
    require(fs::create_directory(temp),"temp");
    // Запускаем собственный тестовый процесс из папки с пробелом в имени EXE.
    auto first=temp/L"Local game.exe",second=temp/L"Second.EXE";
    fs::copy_file(fs::absolute(argv[0]),first);
    fs::copy_file(library.base/L"build/launcher/SDL3.dll",temp/L"SDL3.dll");
    std::ofstream(second)<<"test";
    {
        GameLibrary local(temp);
        for(const auto& game:local.games) require(!game.available,"empty library exposes a template");
        auto i=local.addGame(first);
        require(local.games[i].available,"added game hidden");
        require(i==local.addGame(first),"duplicate game");
        auto j=local.addGame(second);
        local.games[j].name=L"Second title";
        for(auto& game:local.games)if(game.id==L"quake3") {
            game.displaySize={1366,768};
            game.screenMode=rse::ScreenMode::Windowed;
        }
        local.games[j].recovery=72;
        local.games[j].atmosphere=80;
        local.games[j].geometry=85;
        local.games[j].reconstruction=2;
        for(auto& item:local.games) if(item.meshSupport()){
            item.detail=77;
            rse::applyQuality(item,rse::Quality::Maximum);
        }
        local.save();
        GameLibrary restored(temp);
        for(auto& item:restored.games)
            require(item.meshSupport()==item.smoothModels && item.meshSupport()==item.hdTextures,"Mesh setting scope and persistence");
        for(auto& item:restored.games) if(item.meshSupport()) {
            require(item.quality==rse::Quality::Maximum && item.worldTextures,"Save maximum per game");
            rse::applyQuality(item,rse::Quality::Custom);
            require(item.detail==77 && !item.worldTextures,"Manual settings survive restart");
        }
        for(auto& game:restored.games)if(game.id==L"quake3") {
            require(game.displaySize.width==1366 && game.displaySize.height==768 &&
                    game.screenMode==rse::ScreenMode::Windowed,"Display mode and pixel dimensions round trip");
        }
        require(restored.games.at(j).reconstruction==2,"Frame reconstruction round trip");
        require(restored.games.at(j).geometry==85 && restored.games.at(j).atmosphere==80,"Scene shading round trip");
        require(restored.games.at(j).executable==second,"restored path");
        restored.games.at(i).enhance=true;
        restored.games.at(i).windowFilter=true;
        DWORD baseline{};
        SIZE_T initialBytes{},previousBytes{};
        int increases{};
        for(int cycle=0;cycle<=20;++cycle) {
            fs::remove(temp/L"launched.txt");
            restored.run(i);
            for(int wait=0;wait<500 && restored.running();++wait) Sleep(10);
            require(!restored.running() && fs::exists(temp/L"launched.txt"),"launcher working directory");
            require(restored.active==-1 && restored.output.status().empty(),"session still active");
            DWORD handles{};
            require(GetProcessHandleCount(GetCurrentProcess(),&handles)!=0,"process counters");
            PROCESS_MEMORY_COUNTERS_EX memory{};
            require(GetProcessMemoryInfo(GetCurrentProcess(),reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&memory),
                                         sizeof(memory))!=0,"memory counters");
            if(!cycle) {
                baseline=handles;
                initialBytes=memory.PrivateUsage;
            } else if(memory.PrivateUsage>previousBytes) ++increases;
            previousBytes=memory.PrivateUsage;
            if(cycle==20) {
                std::cout<<"20 launches, handles "<<baseline<<" -> "<<handles<<"\n";
                std::cout<<"Private KiB "<<initialBytes/1024<<" -> "<<memory.PrivateUsage/1024
                         <<", increases "<<increases<<"/20\n";
                require(increases<20,"monotonic private memory growth");
                require(handles<=baseline+2,"process handle leak");
            }
        }
        restored.removeGame(i);
        GameLibrary finalList(temp);
        auto& last=finalList.games.at(i);
        require(last.name==L"Second title" && last.recovery==72 && last.windowFilter,"restored profile");
        require(fs::exists(first) && fs::exists(second),"files preserved");
        bool rejected=false;
        try { finalList.addGame(temp/L"notes.txt"); }
        catch(const winrt::hresult_invalid_argument&) { rejected=true; }
        require(rejected,"non-executable");
        std::cout<<"Local games: duplicate, reload, rename, removal and validation passed.\n";
    }
    {
        auto apps=temp/L"steamapps";
        fs::create_directories(apps/L"common/Shared folder");
        for(int id:{10,70,71}) {
            std::ofstream out(apps/("appmanifest_"+std::to_string(id)+".acf"));
            out<<"appid "<<id<<"\nname \"Example "<<id<<"\"\ninstalldir \"Shared folder\"\nStateFlags "<<(id==71?1026:4);
        }
        auto entries=rse::steam::installed(fs::path(temp.generic_wstring()));
        require(entries.size()==2,"ignore partial installations");
        require(entries.front().folder.native()==(apps/L"common"/L"Shared folder").native(),"canonical Steam separators");
        GameLibrary local(temp);
        for(auto& game:entries) local.addGame(game.folder,false,game.appId);
        local.save();
        GameLibrary loaded(temp);
        require(loaded.games.back().steamId==70 && loaded.games.at(loaded.games.size()-2).steamId==10,
                "Steam shared directory");
        auto hl=static_cast<unsigned>(loaded.games.size()-1);
        auto original=loaded.artwork(hl);
        auto scene=loaded.comparisons(hl)/L"Gameplay 01/before.png";
        fs::create_directories(scene.parent_path());
        std::ofstream(scene)<<"fixture";
        require(loaded.artwork(hl)==(original.empty()?scene:original) && loaded.artwork(hl-1)!=scene,"Steam preview identity");
        fs::remove(scene);
        require(loaded.artwork(hl)==original,"Missing preview fallback");
        const auto moved=temp/L"Moved Steam";
        fs::create_directory(moved);
        fs::rename(apps,moved/L"steamapps");
        require(!loaded.installed(hl),"Steam path unavailable");
        loaded.relocate(hl,{},moved);
        GameLibrary reread(temp);
        require(reread.installed(hl) && !reread.installed(hl-1) &&
            reread.comparisons(hl)==loaded.comparisons(hl),"Steam rescan by app ID");
        std::cout<<"Steam: offline fixtures, shared folder, incomplete download and reload passed.\n";
    }
    {
        auto dir=temp/L"light-profile";
        auto data=dir/L"_appdata_";
        fs::create_directories(data);
        require(rse::xray::lighting(dir,true)==L"-r2","R2 fallback without user settings");
        std::ofstream(data/L"user.ltx")<<"renderer renderer_r1\nrs_fullscreen on\nr2_sun_details off\nbind forward kW\n";
        auto readText=[](const fs::path& path){
            std::ifstream stream(path);
            return std::string(std::istreambuf_iterator<char>(stream),{});
        };
        auto base=readText(data/L"user.ltx");
        require(rse::xray::lighting(dir,true)==L"-r2 -ltx rse-dynamic.ltx","X-Ray isolated settings");
        auto copy=readText(data/L"rse-dynamic.ltx");
        require(copy.find("rs_fullscreen off")!=copy.npos && copy.find("r2_sun_details on")!=copy.npos &&
                copy.find("bind forward kW")!=copy.npos && copy.find("renderer_r1")==copy.npos,"X-Ray lighting and controls");
        std::ofstream(data/L"rse-dynamic.ltx")<<"custom\n";
        rse::xray::lighting(dir,true);
        require(readText(data/L"rse-dynamic.ltx")=="custom\n" && readText(data/L"user.ltx")==base,
                "X-Ray profile preserved");
    }
    {
        using rse::steam::options;
        using rse::ScreenMode;
        require(rse::formatOf({1360,768})==L"16:9" && rse::formatOf({1176,664})==L"16:9" &&
                rse::formatOf({1280,1024})==L"5:4" && rse::formatOf({3440,1440})==L"21:9","Display families");
        require(options(280,false,1024,768,30,false,ScreenMode::Fullscreen)==
                L" -fullscreen -w 1024 -h 768 -novid","Source fullscreen");
        require(options(220,true,2560,1440,60,false,ScreenMode::Borderless)==
                L" -windowed -noborder -x 0 -y 0 -w 2560 -h 1440 -novid","Source borderless");
        Game source(L"test",L"Source",L"DX9",L"");
        source.steamId=280;
        source.enhance=source.windowFilter=true;
        auto catalog=rse::displayCatalog(source);
        require(!catalog.modes.empty(),"Desktop modes missing");
        source.screenMode=ScreenMode::Fullscreen;
        auto exclusive=rse::displayCatalog(source);
        require(!source.captureFrames() && !exclusive.modes.empty(),"Exclusive capture");
        for(auto& entry:exclusive.modes)require(entry.physical,"Virtual size in fullscreen");
        source.screenMode=ScreenMode::Borderless;
        require(source.captureFrames() && source.viewport().width==catalog.current.width &&
                source.viewport().height==catalog.current.height,"Borderless native size");
        std::cout<<"Display modes: "<<catalog.modes.size()<<" window sizes, "<<exclusive.modes.size()<<" physical modes.\n";
        require(options(70,true,0,0,240)==L" -windowed -w 1280 -h 720 -novid +fps_override 0 +fps_max 100","GoldSrc safe limit without raw projections");
        require(options(70,false,1920,1080,100).find(L"r_shadows")==std::wstring::npos,"No forced shadow on original");
        require(options(10,true,1920,1080,100).find(L"r_shadows")==std::wstring::npos,"Do not change multiplayer shadows");
        require(options(10,true,1920,1080,60).ends_with(L"+fps_max 60"),"CS cap");
        require(options(70,true,0,0,100,true).ends_with(L" +map c1a0"),"Anomalous Materials entrance");
        require(options(10,true,0,0,100,true).ends_with(L" +maxplayers 1 +sv_lan 1 +map de_dust2"),"Local CS map");
        require(options(10,true,0,0,100).find(L"+map")==std::wstring::npos,"Normal CS launch");
        require(options(24790,true,1600,900,100)==L" -win -xres 1600 -yres 900","SAGE original game speed");
        require(options(24790,false,0,0,60).empty() && options(4500,true,0,0,100).empty(),"unrelated games");
        std::cout<<"Steam timing and resolution profiles passed.\n";
    }
    {
        using namespace rse::sage;
        require(cameraHeight(1024,768)==310 && cameraHeight(1920,1080)==413 && cameraHeight(3440,1440)==496,
                "wide camera bounds");
        auto folder=temp/L"test-camera";
        fs::create_directory(folder);
        for(bool zero:{false,true}) {
            auto archive=zero?L"INIZH.big":L"INI.big";
            auto source=library.base/L"user-data/compat"/(zero?L"zero":L"generals")/archive;
            if(!fs::exists(source)) continue;
            fs::copy_file(source,folder/archive);
            auto ini=folder/L"Data/INI/GameData.ini";
            configure(folder,zero,true,1920,1080);
            std::ifstream f(ini);
            std::string data(std::istreambuf_iterator<char>(f),{});
            f.close();
            require(data.find("  CameraHeight = 309.0")!=std::string::npos,"starting camera");
            require(data.find("MaxCameraHeight = 413.0")!=std::string::npos,"wide camera");
            configure(folder,zero,false,1920,1080);
            require(!fs::exists(ini),"original camera restored");
            std::ofstream(ini)<<"custom settings";
            bool refused=false;
            try { configure(folder,zero,true,1920,1080); }
            catch(const winrt::hresult_error&) { refused=true; }
            require(refused && fs::file_size(ini)==15,"protect mod");
            fs::remove(ini);
        }
        std::cout<<"Camera: aspect, restore and mod protection passed.\n";
    }
    unsigned shooters=0;
    for(auto game:library.games) {
        if(game.external()) continue;
        game.layout()=rse::defaults(game.id);
        verify(game,temp/game.id);
        if(game.shooter()) ++shooters;
    }
    require(shooters==5,"five shooters");
    fs::remove_all(temp);
    std::cout<<library.games.size()<<" profiles, "<<shooters<<" shooter layouts passed.\n";
} catch(const winrt::hresult_error& e) {
    std::cerr<<winrt::to_string(e.message())<<'\n';
    return 1;
} catch(const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
