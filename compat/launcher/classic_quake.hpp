/**
 * Подключает классические данные Quake к комплектному Ironwail.
 * Используется карточкой игры, фоновым построителем BSP и запуском.
 * Рабочие каталоги разделены по установкам, исходные файлы только читаются.
 */
#pragma once
#include "library.hpp"
#include <fstream>
#include <winrt/base.h>

namespace rse::classic {
namespace fs=std::filesystem;

/// Отличает классическую Quake от переизданий KEX и других игр на том же движке.
inline bool matches(const Game& g) {
    if(!g.external())return false;
    if(g.steamId)return g.steamId==2310;
    if(g.gogId)return g.gogId==1435828198u;
    auto name=g.executable.filename();
    for(auto entry:{L"quake.exe",L"glquake.exe",L"winquake.exe",L"vquake.exe",L"qlaunch.exe",
                    L"ironwail.exe",L"quakespasm.exe",L"vkquake.exe"}){
        if(_wcsicmp(name.c_str(),entry))continue;
        std::error_code ec;
        return fs::is_regular_file(g.executable.parent_path()/L"id1/pak0.pak",ec);
    }
    return false;
}

/// Применяет настройки движка только к временной копии профиля запуска.
inline void configure(Game& g){
    g.id=L"quake";
    g.executable.clear();
    g.steamId=g.gogId=0;

}

/// Возвращает изолированный каталог для данных выбранного магазина или локального EXE.
inline fs::path folder(const Game& g,const fs::path& base){
    if(!g.steamId && (g.galleryId.empty() || g.galleryId.find_first_not_of(L"0123456789")!=std::wstring::npos))
        throw winrt::hresult_invalid_argument(L"Invalid gallery identifier.");
    return base/L"user-data/compat/ironwail"/g.selectionKey()/L"quake";
}

/// Обновляет файлы через временную копию, не затрагивая сохранения.
inline bool syncFile(const fs::path& src,const fs::path& dest){
    if(fs::is_regular_file(dest) && fs::file_size(src)==fs::file_size(dest) &&
       fs::last_write_time(src)==fs::last_write_time(dest))return false;
    auto tmp=dest;
    tmp+=L".rse-"+std::to_wstring(GetCurrentProcessId());
    fs::copy_file(src,tmp);
    if(!MoveFileExW(tmp.c_str(),dest.c_str(),MOVEFILE_REPLACE_EXISTING)){
        auto error=GetLastError();
        std::error_code ec;
        fs::remove(tmp,ec);
        winrt::throw_hresult(HRESULT_FROM_WIN32(error));
    }
    return true;
}

/// Переносит только PAK пользователя и проверенный набор файлов из поставки RSE.
/// При неполной установке прерывает запуск до загрузки движка.
inline void prepare(const Game& g,const fs::path& dest,const fs::path& port){
    const auto data=(g.steamId?g.executable:g.executable.parent_path())/L"id1";
    if(!fs::is_regular_file(port/L"ironwail.exe") || !fs::is_regular_file(port/L"SDL2.dll") ||
       !fs::is_regular_file(port/L"ironwail.pak"))
        throw winrt::hresult_invalid_argument(L"RSE Ironwail is missing. Reinstall RSE.");
    fs::create_directories(dest/L"id1");
    for(int i=0;i<2;++i){
        auto name=L"pak"+std::to_wstring(i)+L".pak";
        auto file=data/name;
        if(i && !fs::exists(file)){
            if(fs::exists(dest/L"id1"/name))throw winrt::hresult_invalid_argument(L"Missing id1/pak1.pak");
            break;
        }
        std::ifstream stream(file,std::ios::binary);
        char magic[4]{};
        if(!stream.read(magic,4) || std::string_view(magic,4)!="PACK")
            throw winrt::hresult_invalid_argument(L"Quake requires the original id1 PAK files.");
        if(syncFile(file,dest/L"id1"/name))fs::remove(dest/L"rselumen/pak0.pak");
    }
    for(const auto& entry:fs::directory_iterator(port)){
        auto name=entry.path().filename();
        if(name==L"ironwail.exe" || name==L"ironwail.pak" || !_wcsicmp(name.extension().c_str(),L".dll"))
            syncFile(entry.path(),dest/name);
    }
}
}
