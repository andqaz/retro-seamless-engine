/**
 * Изолированные проверки отката RSE и уборки. Создают только собственные
 * тестовые файлы и не обращаются к установленным играм или профилям.
 */
#define NOMINMAX
#include <windows.h>
#include <chrono>
#include <fstream>
#include <iostream>
#include "../launcher/game_changes.hpp"
#include "../launcher/storage_cleanup.hpp"

namespace fs=std::filesystem;
using namespace rse;
namespace {
void check(bool ok,const char* reason) {
    if(!ok) throw std::runtime_error(reason);
}

std::string read(const fs::path& file) {
    std::ifstream in(file);
    return std::string(std::istreambuf_iterator<char>(in),{});
}

void journal(const fs::path& data) {
    auto game=data/L"quake";
    fs::create_directories(game/L"id1");
    auto input=game/L"id1/rseinput.cfg";
    auto video=game/L"id1/rsevideo.cfg";
    std::ofstream(input)<<"original";
    {
        GameChanges tx(data,L"quake");
        std::ofstream(input)<<"interrupted";
        std::ofstream(video)<<"new";
    }
    check(read(input)=="original" && !fs::exists(video),"failed launch rollback");
    {
        GameChanges tx(data,L"quake");
        std::ofstream(input)<<"updated";
        std::ofstream(video)<<"new";
        tx.commit();
    }
    {
        GameChanges same(data,L"quake");
        same.commit();
    }
    auto list=GameChanges::history(data,L"quake");
    check(list.size()==1,"empty record");
    std::ofstream(video)<<"manual";
    bool blocked=false;
    try { GameChanges::undo(data,L"quake",list.front()); }
    catch(const winrt::hresult_error& e) {blocked=e.code()==E_CHANGED_STATE;}
    check(blocked && read(input)=="updated" && read(video)=="manual","conflict protection");
    std::ofstream(video)<<"new";
    check(GameChanges::undo(data,L"quake",list.front())==2,"undo count");
    check(read(input)=="original" && !fs::exists(video),"exact file rollback");
    check(GameChanges::history(data,L"quake").empty(),"already restored");
    std::cout<<"Journal: launch failure, no-op, conflict and rollback passed\n";
}

void cleanup(const fs::path& data) {
    auto stale=data/L".rse-2026-01-01 12-00-00-000 UTC 123-00000000.tmp";
    auto fresh=data/L".rse-2026-01-01 12-00-00-000 UTC 123-00000001.tmp";
    auto gallery=data/L"screenshots/local-1";
    auto old=fs::file_time_type::clock::now()-std::chrono::hours(48);
    auto write=[&](const fs::path& path){
        fs::create_directories(path.parent_path());
        std::ofstream(path)<<"data";
        fs::last_write_time(path,old);
        fs::last_write_time(path.parent_path(),old);
    };
    auto partial=gallery/L"2026-01-01 12-00-00-000.pending";
    auto complete=gallery/L"2026-01-01 12-00-01-000.pending";
    auto mixed=gallery/L"2026-01-01 12-00-02-000.pending";
    write(stale);
    std::ofstream(fresh)<<"busy";
    write(partial/L"before.png");
    write(complete/L"before.png");
    write(complete/L"after.png");
    write(mixed/L"before.png");
    write(mixed/L"user.sav");
    auto selected=gallery/L"Gameplay 01/before.png";
    write(selected);
    write(data/L"profile-backups/test.json");
    write(data/L"unknown.tmp");
    check(clearTemporaryFiles(data)==2 && !fs::exists(stale) && !fs::exists(partial),"stale files");
    check(fs::exists(fresh) && fs::exists(complete/L"after.png") && fs::exists(mixed/L"before.png") &&
          fs::exists(mixed/L"user.sav") && fs::exists(selected) && fs::exists(data/L"profile-backups/test.json")
          && fs::exists(data/L"unknown.tmp"),"unrelated files");
    check(clearTemporaryFiles(data)==0,"cleanup repeat");
    std::cout<<"Cleanup: age, saved captures, unknown files and repeat passed\n";
}
}

int main() try {
    auto root=fs::absolute(L"maintenance-"+std::to_wstring(GetCurrentProcessId()));
    check(fs::create_directory(root),"test directory");
    journal(root);
    cleanup(root);
    fs::remove_all(root);
    return 0;
} catch(const winrt::hresult_error& e) {
    std::wcerr<<e.message().c_str()<<L"\n";
    return 1;
} catch(const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
