/**
 * Отдельная рабочая папка каждой локальной установки Emperor.
 * Панель подготовки, запуск и поиск дочернего Game.exe используют один ключ.
 */
#pragma once
#include <stdexcept>
#include <fstream>
#include "updates.hpp"
#include "library.hpp"
#include "preparation.hpp"

namespace rse {
/// Определяет локальный загрузчик. Состав установки проверяется при подготовке и запуске.
inline bool localEmperor(const Game& game) {
    return game.external() && !game.steamId &&
           !_wcsicmp(game.executable.filename().c_str(),L"Emperor.exe");
}
/// Подключает модуль камеры только к проверенному варианту английской версии 1.09.
inline bool hasEmperorCamera(const std::filesystem::path& exe){
    constexpr auto digest="3d667dfa7341c469f1ca1d682f979989e171553a789bd5a6788805fa1694fd07";
    constexpr size_t length=2510848;
    if(std::filesystem::file_size(exe)!=length)return false;
    std::string bytes(length,'\0');
    std::ifstream input(exe,std::ios::binary);
    return input.read(bytes.data(),length) && updates::sha256(bytes)==digest;
}
/// Использует проверенный числовой идентификатор карточки, исключая выход из каталога.
inline std::filesystem::path emperorData(const Game& game,const std::filesystem::path& base){
    if(game.galleryId.empty() || game.galleryId.find_first_not_of(L"0123456789")!=std::wstring::npos)
        throw std::invalid_argument("Invalid local game identifier");
    return base/L"user-data/compat"/game.selectionKey();
}
}
