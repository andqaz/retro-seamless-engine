/**
 * Локальный профиль X-Ray для режима динамического освещения R2.
 * Сохраняет управление и звук из user.ltx, не перезаписывает существующие
 * профили. Используется при запуске через Steam и из подготовленной копии.
 */
#pragma once
#include <filesystem>
#include <fstream>
#include <string>
#include <winrt/base.h>

namespace rse::xray {
/// Формирует отдельный конфиг при первом запуске. При недоступной папке
/// оставляет штатный режим R2 без изменения исходной конфигурации.
inline std::wstring lighting(const std::filesystem::path& game,bool windowed){
    namespace fs=std::filesystem;
    constexpr auto fallback=L"-r2";
    auto dir=game/L"_appdata_";
    auto name=windowed?L"rse-dynamic.ltx":L"rse-dynamic-full.ltx";
    auto file=dir/name;
    std::error_code ec;
    if(!fs::is_directory(dir,ec) || fs::is_symlink(dir) || fs::is_symlink(file))return fallback;
    std::wstring args=L"-r2 -ltx "+std::wstring(name);
    if(fs::is_regular_file(file,ec))return args;
    std::ifstream input(dir/L"user.ltx");
    if(!input || fs::file_size(dir/L"user.ltx",ec)>1024*1024)return fallback;
    std::string profile;
    for(std::string line;std::getline(input,line);){
        auto key=line.substr(0,line.find_first_of(" \t"));
        if(key=="renderer" || key=="r2_sun" || key=="r2_sun_details" || key=="r2_sun_near" ||
           key=="r2_ls_ssm_kernel" || key=="r2_ls_psm_kernel" || key=="r2_ls_dsm_kernel" ||
           (windowed && key=="rs_fullscreen"))continue;
        profile+=line+"\r\n";
    }
    if(!input.eof() || profile.empty())return fallback;
    profile+="renderer renderer_r2\r\nr2_sun on\r\nr2_sun_details on\r\nr2_sun_near 20.\r\n"
             "r2_ls_ssm_kernel 1.2\r\nr2_ls_psm_kernel 1.2\r\nr2_ls_dsm_kernel 1.2\r\n";
    if(windowed)profile+="rs_fullscreen off\r\n";
    auto tmp=file;
    tmp+=L".tmp-"+std::to_wstring(GetCurrentProcessId());
    winrt::handle handle(CreateFileW(tmp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr));
    if(handle.get()==INVALID_HANDLE_VALUE)return fallback;
    DWORD count{};
    bool ok=WriteFile(handle.get(),profile.data(),DWORD(profile.size()),&count,nullptr) && count==profile.size();
    handle.close();
    if(ok && MoveFileW(tmp.c_str(),file.c_str()))return args;
    DeleteFileW(tmp.c_str());
    return fallback;
}
}
