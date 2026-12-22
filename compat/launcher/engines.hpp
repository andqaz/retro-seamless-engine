/**
 * Командные строки портативных движков и их штатные файлы настроек.
 * Вызывается только для подготовленной копии в user-data/compat.
 */
#pragma once
#include "library.hpp"

namespace rse {
/// Записывает профиль управления шутера и возвращает аргументы его загрузки.
/// При выключенном режиме не меняет привязки. Ошибки файлов прерывают запуск.
std::wstring controls(const Game& game,const std::filesystem::path& dir);
/// Настраивает движок, возвращает его параметры и задаёт путь EXE.
std::wstring engine(const Game& game,const std::filesystem::path& dir,std::filesystem::path& exe);
}
