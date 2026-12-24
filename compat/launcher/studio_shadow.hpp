/**
 * Обновление адаптера теней только внутри подготовленного одиночного мода RSE.
 * Клиент игры берётся из локальной установки. Неизвестные файлы сохраняются,
 * переключение выполняется атомарно после проверки обеих копий.
 */
#pragma once
#include "geometry_job.hpp"
#include <fstream>
#include <cstring>
#include <algorithm>
#include <winrt/base.h>

namespace rse::geometry {
/// Проверяет содержимое двух модулей без загрузки их в процесс лаунчера.
inline bool sameBinary(const std::filesystem::path& a,const std::filesystem::path& b) {
    namespace fs=std::filesystem;
    if(!fs::is_regular_file(a) || !fs::is_regular_file(b))return false;
    auto size=fs::file_size(a);
    if(!size || fs::file_size(b)!=size)return false;
    std::ifstream left(a,std::ios::binary),right(b,std::ios::binary);
    std::array<char,16384> x{},y{};
    while(size) {
        auto n=static_cast<std::streamsize>(std::min<uintmax_t>(x.size(),size));
        if(!left.read(x.data(),n) || !right.read(y.data(),n) || std::memcmp(x.data(),y.data(),size_t(n)))return false;
        size-=n;
    }
    return true;
}

/// Передаёт настройки через каталог мода, поскольку Steam не наследует среду RSE.
inline void writeStudioProfile(const Job& job,const Game& g) {
    auto path=job.dest/L"cl_dlls/rse-light.ini";
    if(std::filesystem::is_symlink(path))throw winrt::hresult_invalid_argument(L"Unexpected Studio profile link.");
    auto tmp=path;
    tmp+=L".tmp";
    HANDLE file=CreateFileW(tmp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(file==INVALID_HANDLE_VALUE)winrt::throw_last_error();
    std::string line="RSE1";
    for(int value:{g.detail,g.color,g.edges,g.recovery,g.light,g.surface,g.glow,g.atmosphere,g.geometry,g.reconstruction,int(g.split)})
        line+=" "+std::to_string(value);
    if(g.cleanTextures)line+=" 1";
    DWORD written{};
    bool ok=WriteFile(file,line.data(),DWORD(line.size()),&written,nullptr) && written==line.size();
    CloseHandle(file);
    if(!ok || !MoveFileExW(tmp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)) {
        DeleteFileW(tmp.c_str());
        throw winrt::hresult_error(E_FAIL,L"Cannot write Studio lighting profile.");
    }
}

/// Готовит только клиент освещения. В штатные каталоги игры ничего не записывает.
inline void prepareStudio(const Job& job,const std::filesystem::path& modules,bool lumen2) {
    namespace fs=std::filesystem;
    if(!job.gold)return;
    // Без liblist.gam Steam не регистрирует ещё одну игру. Ресурсы берутся из valve.
    if(job.dest!=job.source/L"rse_runtime" || fs::exists(job.dest/L"liblist.gam"))
        throw winrt::hresult_invalid_argument(L"Unexpected Studio directory.");
    fs::create_directory(job.dest);
    if(fs::canonical(job.dest)!=fs::canonical(job.source)/L"rse_runtime")
        throw winrt::hresult_invalid_argument(L"Unexpected Studio link.");
    fs::create_directory(job.dest/L"cl_dlls");
    const auto dir=job.dest/L"cl_dlls";
    const auto current=dir/L"client.dll",base=dir/L"rsebase.dll";
    const auto source=job.source/L"valve/cl_dlls/client.dll",adapter=modules/(lumen2?L"rseStudio.dll":L"rseStudioClassic.dll");
    if(fs::canonical(dir).parent_path()!=fs::canonical(job.dest) ||
       fs::canonical(job.dest).parent_path()!=fs::canonical(job.source) ||
       fs::equivalent(dir,source.parent_path()) || fs::is_symlink(current) || fs::is_symlink(base) ||
       fs::is_symlink(dir/L"rse-installed.bin") || fs::canonical(job.dest).filename()!=job.dest.filename())
        throw winrt::hresult_invalid_argument(L"Studio requires a separate RSE mod.");
    const bool stock=!fs::exists(current) || sameBinary(current,source);
    if(!stock && !sameBinary(current,adapter) && !sameBinary(current,dir/L"rse-installed.bin"))
        throw winrt::hresult_invalid_argument(L"Unexpected client in the RSE mod. Files left unchanged.");
    if(stock && fs::exists(dir/L"rse-installed.bin") && !sameBinary(dir/L"rse-installed.bin",adapter))
        throw winrt::hresult_invalid_argument(L"Unexpected adapter backup in Studio folder.");
    if(!fs::exists(base))fs::copy_file(source,base);
    if(!sameBinary(source,base))
        throw winrt::hresult_invalid_argument(L"Studio base client differs from this installation.");
    if(sameBinary(current,adapter) && sameBinary(adapter,dir/L"rse-installed.bin"))return;
    auto pending=dir/(L"rse-pending-"+std::to_wstring(GetCurrentProcessId())+L".tmp");
    fs::copy_file(adapter,pending);
    if(!MoveFileExW(pending.c_str(),current.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)) {
        auto err=GetLastError();
        std::error_code ec;
        fs::remove(pending,ec);
        throw winrt::hresult_error(HRESULT_FROM_WIN32(err),L"Cannot switch Studio client. Close the mod first.");
    }
    if(fs::exists(dir/L"rse-installed.bin"))fs::remove(dir/L"rse-installed.bin");
    fs::copy_file(adapter,dir/L"rse-installed.bin");
}
}
