/**
 * Подготовка копии игры без записи в исходные файлы. RSESkin проверяет
 * каталог моделей и использует готовый результат при неизменном источнике.
 */
#define NOMINMAX
#include "geometry_job.hpp"
#include "localization.hpp"
#include <winrt/base.h>
#include <fstream>

namespace rse::geometry {
namespace fs=std::filesystem;
fs::path sourceContent(const Game& game) {
    if(!game.external()) return {};
    auto folder=game.steamId?game.executable:game.executable.parent_path();
    // Несколько приложений Steam могут разделять один и тот же hl2.exe.
    if(game.steamId==280) return folder/"hl1";
    if(game.steamId==220) return folder/"hl2";
    if(game.steamId || _wcsicmp(game.executable.filename().c_str(),L"hl2.exe"))return {};
    std::error_code ec;
    if(fs::is_regular_file(folder/"hl2/gameinfo.txt",ec))return folder/"hl2";
    return {};
}

bool supportsFiles(const Game& game) {
    if(game.localModels())return true;
    if(!game.external() || game.studioAvailable())return false;
    if(game.steamId)return !sourceContent(game).empty() ||
        game.steamId==4500 || game.steamId==2229890;
    return true;
}

Job plan(const Game& game,const fs::path& root) {
    if(game.studioAvailable()) {
        if(!game.enhance || !game.preferStudio)return {};
        Job runtime;
        runtime.gold=true;
        runtime.source=game.steamId?game.executable:game.executable.parent_path();
        runtime.dest=runtime.source/L"rse_runtime";
        runtime.exe=runtime.source/L"hl.exe";
        return runtime;
    }
    if(!supportsFiles(game) || !game.modelQuality || game.modelQuality>4 || game.modelQuality<0)return {};
    Job job;
    job.level=game.modelQuality;
    if(game.id==L"generals" || game.id==L"zero") {
        if(game.network.join)return {};
        job.source=root/L"user-data/compat"/game.id;
        job.dest=root/L"user-data/geometry"/(std::to_wstring(job.level)+(game.id==L"generals"?L"-w3d-v2":L"-w3d"))/game.id;
        job.exe=job.dest/(game.id==L"generals"?L"game.dat":L"generalszh.exe");
        return job;
    }
    if(game.id==L"ut99") {
        if(game.network.join)return {};
        job.source=root/L"user-data/compat"/game.id;
        job.dest=root/L"user-data/geometry"/game.id/std::to_wstring(job.level);
        job.exe=job.dest/L"System/UnrealTournament.exe";
        return job;
    }
    if(game.id==L"emperor") {
        job.source=root/L"user-data/compat"/game.id;
        job.dest=root/L"user-data/geometry"/game.id/(job.level==4?L"4-motion-v2":std::to_wstring(job.level));
        job.exe=job.dest/L"Emperor.exe";
        return job;
    }
    job.source=game.steamId?game.executable:game.executable.parent_path();
    auto leaf=game.executable.filename();
    std::error_code ec;
    const auto mode=std::to_wstring(job.level);
    const auto key=game.steamId?L"steam-"+std::to_wstring(game.steamId):L"local-"+game.galleryId;
    job.dest=root/L"user-data/geometry"/key/(game.steamId==2229890?mode+L"-w3d":mode);
    if(auto content=sourceContent(game);!content.empty()) {
        job.sourceEngine=true;
        job.worldLighting=game.effects;
        job.exe=job.source/"hl2.exe";
        job.source=content;
        if(job.level==4)job.dest=job.dest.parent_path()/L"4-dense";
        job.dest/=content.filename();
        return job;
    }
    if(!game.steamId && !_wcsicmp(job.source.filename().c_str(),L"System") &&
       fs::is_regular_file(job.source/"Core.u",ec) && fs::is_directory(job.source.parent_path()/"Maps",ec)) {
        job.source=job.source.parent_path();
        job.exe=job.dest/"System"/leaf;
        return job;
    }
    if(game.steamId==4500)job.exe=job.dest/L"bin/XR_3DA.exe";
    else if(game.steamId==2229890)job.exe=job.dest/L"Game.exe";
    else if(!game.steamId)job.exe=job.dest/leaf;
    else return {};
    return job;
}
void build(const Job& job) {
    auto tool=executableDirectory()/L"RSESkin.exe";
    auto cmd=L"\""+tool.wstring()+(job.worldLighting?L"\" --source-lit \"":job.sourceEngine?L"\" --source \"":L"\" --prepare \"")+job.source.wstring()+L"\" \""+
             job.dest.wstring()+L"\" "+std::to_wstring(job.level);
    STARTUPINFOW startup{};
    startup.cb=sizeof(startup);
    PROCESS_INFORMATION pi{};
    winrt::check_bool(CreateProcessW(tool.c_str(),cmd.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,
                                    nullptr,nullptr,&startup,&pi));
    CloseHandle(pi.hThread);
    DWORD result=1;
    if(WaitForSingleObject(pi.hProcess,INFINITE)==WAIT_OBJECT_0)GetExitCodeProcess(pi.hProcess,&result);
    CloseHandle(pi.hProcess);
    if(result || !fs::is_regular_file(job.exe) || !fs::exists(job.dest/L"rse-ready.txt"))
        throw winrt::hresult_error(E_FAIL,L"Cannot prepare geometry. Check the format, free space and existing copy. Select Off to use the original game.");
}
std::wstring summary(const Job& job) {
    uint64_t hash{};
    unsigned count{},total{},unknown{};
    if(!job.level || !(std::ifstream(job.dest/L"rse-ready.txt")>>hash>>count>>total>>unknown))return {};
    if(job.exe.filename()==L"Emperor.exe") {
        unsigned models=0,textures=0;
        std::ifstream file(job.dest/L"rse-models.tsv");
        for(std::string line;std::getline(file,line);)if(line.starts_with("enhanced\t")) {
            const auto ext=fs::path(line.substr(9,line.find('\t',9)-9)).extension();
            if(!_wcsicmp(ext.c_str(),L".xbf"))++models;
            if(!_wcsicmp(ext.c_str(),L".tga"))++textures;
        }
        return std::wstring(i18n::label(L"Models updated"))+L": "+std::to_wstring(models)+
            L" · "+i18n::label(L"Textures updated")+L": "+std::to_wstring(textures);
    }
    return std::wstring(i18n::label(L"Models processed"))+L": "+std::to_wstring(count)+L"/"+
        std::to_wstring(total)+L" · "+i18n::label(L"Unresolved")+L": "+std::to_wstring(unknown);
}
}
