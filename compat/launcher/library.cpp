/**
 * Хранение пользовательских профилей и расчёт времени кадра по журналу
 * RSE. Неполная последняя строка во время записи кадра не учитывается.
 */
#define NOMINMAX
#include "library.hpp"
#include "preparation.hpp"
#include "geometry_job.hpp"
#include <algorithm>
#include <numeric>
#include <cmath>
#include <winrt/Windows.Foundation.h>
#include "local_emperor.hpp"
using namespace winrt;
namespace fs=std::filesystem;

GameLibrary::GameLibrary(fs::path directory,Defaults) : paths(rse::AppPaths::resolve(directory)), base(paths.root), store(base), games{
    {L"generals",L"Generals",L"Direct3D 8",L"docs/compat/generals.png",30},
    {L"emperor",L"Emperor: Battle for Dune",L"Direct3D 7",L"docs/compat/emperor.png",60},
    {L"quake3",L"Quake III Arena",L"OpenGL",L"docs/compat/rsecheck.jpg",120},
    {L"doom",L"The Ultimate DOOM",L"UZDoom",L"docs/doom95-e1m1.png",120},
    {L"quake",L"Quake",L"Ironwail",L"",120},
    {L"quake2",L"Quake II",L"Yamagi",L"docs/quake2-1280.png",120},
    {L"ut99",L"Unreal Tournament",L"OldUnreal 469",L"",120},
    {L"zero",L"Generals: Zero Hour",L"Direct3D 8",L"",30},
    {L"dune",L"Dune 2000",L"cnc-ddraw",L"",30},
    {L"cnc",L"Command & Conquer",L"VanillaTD",L"",60},
} {
    for(auto& game:games) if(!game.layer() && game.shooter()) {
        game.filter=4;
        game.smooth=true;
    }
    for(auto& game:games) if(game.id==L"zero") {
        game.filter=4;
        game.smooth=true;
        game.enhance=true;
    }
    // Проверяем один раз при загрузке, без обращения к диску при поиске.
    for(auto& game:games) {
        const auto dir=base/L"user-data/compat"/game.id;
        std::error_code error;
        game.available=fs::is_regular_file(dir/rse::preparedExecutable(game.id),error);
        auto pad=game.layout();
        pad.controller=true;
        rse::addLayout(game.layouts,std::move(pad),L"Gamepad");
    }
}

void GameLibrary::adopt(GameLibrary& source) {
    games.swap(source.games);
    paneWidth=source.paneWidth;
    librarySort=source.librarySort;
    librarySources=source.librarySources;
    importSources=source.importSources;
    importSort=source.importSort;
    lastGame=source.lastGame;
    autoUpdate=source.autoUpdate;
    language=source.language;
    theme=source.theme;
    windowMode=source.windowMode;
    refreshRate=source.refreshRate;
    comparisonMode=source.comparisonMode;
    previewCache=source.previewCache;
    showCovers=source.showCovers;
    legacy=source.legacy;
    damaged=false;
}

GameLibrary::GameLibrary(fs::path directory):GameLibrary(directory,Defaults{}) {
    try {
        const auto& bytes=store.open();
        if(!bytes) return;
        try {
            GameLibrary candidate(base,Defaults{});
            candidate.loadDocument(*bytes);
            adopt(candidate);
            return;
        } catch(const hresult_error& e) {
            if(e.code()==E_NOTIMPL) throw;
            damaged=true;
        }
        for(const auto& name:backups()) {
            try {
                restoreProfiles(name);
                profileNotice=L"Profiles recovered from "+name+L". The damaged file was preserved.";
                return;
            } catch(const hresult_error& e) {
                OutputDebugStringW(e.message().c_str());
            }
        }
        profileNotice=L"Cannot recover profiles. The original file is protected. Check Settings > Profile backups.";
    } catch(const hresult_error& e) {
        blocked=true;
        profileNotice=e.message().c_str();
    }
}

GameLibrary::~GameLibrary() {
    output.stop();
    if(process) CloseHandle(process);
}

void GameLibrary::save() const {
    if(blocked || damaged) throw hresult_error(E_ACCESSDENIED,L"Profiles are protected. Check Settings > Profile backups.");
    store.commit(document(),legacy?L"migration":L"auto");
    legacy=false;
}

void GameLibrary::backupProfiles() const {
    if(blocked || damaged) throw hresult_error(E_ACCESSDENIED,L"Repair the current file before making a backup.");
    store.backup(document());
}

void GameLibrary::restoreProfiles(const std::wstring& name) {
    if(blocked || running()) throw hresult_error(E_ACCESSDENIED,L"Close the game and check profile access before restoring.");
    GameLibrary candidate(base,Defaults{});
    auto bytes=store.readBackup(name);
    candidate.loadDocument(bytes);
    store.commit(std::move(bytes),damaged?L"damaged":L"before-restore");
    adopt(candidate);
    profileNotice.clear();
}

namespace {
// Отсутствие ключа не означает выход из игры. Учитываем только явное состояние Steam.
enum class SteamState { Unknown, Stopped, Running };
SteamState steamState(unsigned id) {
    if(!id)return SteamState::Unknown;
    DWORD value{},size=sizeof(value);
    auto key=L"Software\\Valve\\Steam\\Apps\\"+std::to_wstring(id);
    if(RegGetValueW(HKEY_CURRENT_USER,key.c_str(),L"Running",RRF_RT_REG_DWORD,
                    nullptr,&value,&size)!=ERROR_SUCCESS)return SteamState::Unknown;
    return value?SteamState::Running:SteamState::Stopped;
}
}

void GameLibrary::endSession() {
    fpsOverlay.stop();
    output.stop();
    camera.stop();
    if(process)CloseHandle(process);
    process=nullptr;
    launchDeadline=0;
    steamStarted=false;
    active=-1;
    sessionCapture=false;
    sessionMode.clear();
}

bool GameLibrary::forceClose(DWORD confirmed){
    if(!confirmed || gamePid()!=confirmed || WaitForSingleObject(process,0)!=WAIT_TIMEOUT)return false;
    HANDLE target=OpenProcess(PROCESS_TERMINATE,FALSE,confirmed);
    if(!target)return false;
    const bool stopped=WaitForSingleObject(process,0)==WAIT_TIMEOUT && TerminateProcess(target,1);
    CloseHandle(target);
    return stopped;
}

bool GameLibrary::requestClose(){
    if(!process || WaitForSingleObject(process,0)!=WAIT_TIMEOUT)return false;
    struct Target {DWORD pid; HWND window; } target{GetProcessId(process),nullptr};
    EnumWindows([](HWND w,LPARAM data)->BOOL{
        auto& t=*reinterpret_cast<Target*>(data);
        DWORD pid{};
        GetWindowThreadProcessId(w,&pid);
        if(pid!=t.pid || !IsWindowVisible(w) || GetWindow(w,GW_OWNER))return TRUE;
        t.window=w;
        return FALSE;
    },reinterpret_cast<LPARAM>(&target));
    if(!target.window || WaitForSingleObject(process,0)!=WAIT_TIMEOUT)return false;
    return PostMessageW(target.window,WM_CLOSE,0,0)!=FALSE;
}

bool GameLibrary::running() {
    if(active<0)return false;
    const auto& game=games.at(active);
    const bool canTransfer=rse::localEmperor(game) || game.steamId || game.gogId==1441704824u || game.id==L"emperor" || game.id==L"dune";
    if(process && WaitForSingleObject(process,0)==WAIT_TIMEOUT) {
        if(canTransfer)findGameWindow();
        if(game.showFps)fpsOverlay.follow(gamePid(),output,sessionCapture);
        return true;
    }
    const auto state=steamState(game.steamId);
    if(state==SteamState::Running)steamStarted=true;
    if(process) {
        if(!canTransfer) { endSession(); return false; }
        output.stop();
        CloseHandle(process);
        process=nullptr;
        // Короткое ожидание нужно только при передаче управления от загрузчика.
        launchDeadline=GetTickCount64()+3500;
        steamStarted=game.steamId!=0;
    }
    if(launchDeadline && findGameWindow()) {
        launchDeadline=0;
        return true;
    }
    if(steamStarted && state==SteamState::Stopped) { endSession(); return false; }
    if(GetTickCount64()<launchDeadline)return true;
    endSession();
    return false;
}

fs::path GameLibrary::recording(unsigned index) const {
    const auto& game=games.at(index);
    if(game.localModels() && game.modelQuality) {
        auto job=rse::geometry::plan(game,base);
        if(job.level)return job.dest/L"rse-frames.csv";
    }
    return base/L"user-data/compat"/game.id/L"rse-frames.csv";
}

fs::path GameLibrary::exportRecording(unsigned index) const {
    auto dir=base/L"user-data/compat/reports";
    fs::create_directories(dir);
    SYSTEMTIME t{};
    GetLocalTime(&t);
    wchar_t stamp[64]{};
    swprintf_s(stamp,L"-%04u%02u%02u-%02u%02u%02u-%03u.csv",t.wYear,t.wMonth,t.wDay,t.wHour,t.wMinute,t.wSecond,t.wMilliseconds);
    auto dest=dir/(games.at(index).id+stamp);
    fs::copy_file(recording(index),dest);
    return dest;
}
