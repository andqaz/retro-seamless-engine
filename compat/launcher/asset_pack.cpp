/**
 * Локальный набор моделей GoldSrc для Studio OpenGL.
 * Проверяет модели и внешние анимации по манифесту. Переключает целый каталог
 * перед запуском, не изменяя файлы Steam и не регистрируя отдельный мод.
 */
#define NOMINMAX
#include <windows.h>
#include <bcrypt.h>
#include <fstream>
#include <vector>
#include "asset_pack.hpp"
#pragma comment(lib,"bcrypt.lib")

namespace rse::assets {
namespace fs=std::filesystem;
namespace {
struct Entry { const wchar_t* name; unsigned size; const char* digest; };
constexpr Entry models[]{
#include "valve_hd.inc"
};
constexpr auto marker=L".rse-valve-hd-v1";

bool plain(const fs::path& path) {
    auto attributes=GetFileAttributesW(path.c_str());
    return attributes!=INVALID_FILE_ATTRIBUTES && !(attributes&FILE_ATTRIBUTE_REPARSE_POINT);
}

bool matches(const fs::path& path, const Entry& entry) {
    std::error_code ec;
    if(!plain(path) || fs::file_size(path,ec)!=entry.size || ec)return false;
    std::vector<unsigned char> data(entry.size);
    std::ifstream input(path,std::ios::binary);
    if(!input.read(reinterpret_cast<char*>(data.data()),entry.size) || input.peek()!=EOF)return false;
    unsigned char hash[32]{};
    if(BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,data.data(),entry.size,hash,sizeof(hash))<0)return false;
    constexpr char hex[]="0123456789abcdef";
    auto expected=entry.digest;
    for(auto value:hash)
        if(hex[value>>4]!=*expected++ || hex[value&15]!=*expected++)return false;
    return true;
}

bool complete(const fs::path& path) {
    if(!plain(path))return false;
    for(const auto& entry:models)
        if(!matches(path/entry.name,entry))return false;
    return true;
}

[[noreturn]] void conflict(const fs::path& path) {
    throw fs::filesystem_error("RSE model directory conflict",path,std::make_error_code(std::errc::file_exists));
}

bool owned(const fs::path& path) {
    if(!plain(path) || !plain(path/marker) || !fs::is_regular_file(path/marker))return false;
    // Чужие файлы внутри кэша нельзя скрывать при смене профиля.
    for(const auto& file:fs::directory_iterator(path)) {
        auto name=file.path().filename();
        if(name==marker)continue;
        bool known=false;
        for(const auto& entry:models)
            if(!_wcsicmp(name.c_str(),entry.name)) {known=true;break;}
        if(!known || !plain(file.path()) || !file.is_regular_file())return false;
    }
    return true;
}
}

bool available(const fs::path& root) {
    return !root.empty() && plain(root/L"valve_hd") && complete(root/L"valve_hd/models");
}

void apply(const fs::path& root,bool enabled) {
    const auto runtime=root/L"rse_runtime";
    const auto current=runtime/L"models";
    const auto cache=runtime/L".rse-valve-hd";
    if(root.empty() || !plain(runtime))conflict(runtime);
    const bool use=enabled && available(root);
    if(fs::exists(current)) {
        if(!owned(current)) {
            if(use || fs::exists(current/marker))conflict(current);
            return;
        }
        if(use && complete(current))return;
        if(fs::exists(cache))conflict(cache);
        fs::rename(current,cache);
    }
    if(!use)return;
    if(fs::exists(cache)) {
        if(!owned(cache))conflict(cache);
        if(complete(cache)) {
            fs::rename(cache,current);
            return;
        }
        // Сохраняем повреждённый набор для диагностики, не перезаписывая его.
        fs::rename(cache,runtime/(L".rse-invalid-"+std::to_wstring(GetTickCount64())));
    }
    if(!fs::create_directory(cache))conflict(cache);
    std::ofstream tag(cache/marker);
    tag.close();
    if(!tag)conflict(cache);
    for(const auto& entry:models)
        fs::copy_file(root/L"valve_hd/models"/entry.name,cache/entry.name);
    if(!complete(cache))conflict(cache);
    fs::rename(cache,current);
}
}
