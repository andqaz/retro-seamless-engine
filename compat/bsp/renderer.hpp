/**
 * Выбор локальных OpenGL-рендереров с тенями позы и объёмным светом.
 * Вызывается после подключения карт одиночной игры. Штатные файлы остаются
 * доступны оригинальному профилю и сетевому режиму.
 */
#pragma once
#include <filesystem>
#include <string>
#include <string_view>

namespace rse::bsp {
/// Подключает совместимый порт к подготовленной игре. Без порта сохраняет старый запуск.
inline bool selectRenderer(std::wstring_view id,const std::filesystem::path& ports,
    const std::filesystem::path& dir,std::filesystem::path& exe,std::wstring& args){
    namespace fs=std::filesystem;
    const auto source=ports/id;
    if(id==L"quake3"){
        if(!fs::is_regular_file(source/L"ioquake3.exe") ||
           !fs::is_regular_file(source/L"renderer_opengl1.dll") ||
           !fs::is_regular_file(source/L"SDL2.dll"))return false;
        auto pos=args.find(L"+set r_glDriver rsegl");
        if(pos==args.npos)return false;
        exe=source/L"ioquake3.exe";
        args.replace(pos,std::wstring_view(L"+set r_glDriver rsegl").size(),L"+set cl_renderer opengl1 +set r_stencilbits 8");
        args=L"+set fs_basepath \""+dir.wstring()+L"\" +set fs_homepath \""+dir.wstring()+L"\" "+args;
        return true;
    }
    const bool first=id==L"quake";
    if(!first && id!=L"quake2")return false;
    auto src=source/(first?L"ironwail.exe":L"ref_gl3.dll");
    auto target=dir/(first?L"rse_ironwail.exe":L"ref_rse.dll");
    if(!fs::is_regular_file(src))return false;
    std::error_code ec;
    fs::copy_file(src,target,fs::copy_options::update_existing,ec);
    if(ec)return false;
    if(first)exe=target;
    else {
        auto pos=args.find(L"vid_renderer gl3");
        if(pos==args.npos)return false;
        args.replace(pos,16,L"vid_renderer rse");
        args+=L" +set gl_shadows 1";
    }
    return true;
}
}
