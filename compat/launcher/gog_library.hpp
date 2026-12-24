/**
 * Обнаружение локальных изданий GOG для панели импорта RSE.
 * Не требует Galaxy и не запускает команды из манифеста.
 */
#pragma once
#include <filesystem>
#include <vector>

namespace rse::gog {
/// Проверенный путь запуска и идентификатор товара GOG.
struct Entry { unsigned id; std::wstring title; std::filesystem::path exe; };
/// Читает основную задачу игры. Неподходящие манифесты отклоняет с HRESULT.
Entry manifest(const std::filesystem::path& file);
/// Возвращает установленные игры из реестра и стандартных каталогов без дубликатов.
std::vector<Entry> installed();
}
