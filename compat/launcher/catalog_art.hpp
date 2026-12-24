/**
 * Общий поиск оформления по названию. Панель WinUI вызывает эти функции
 * в фоновом потоке с инициализированным WinRT, не меняя источник запуска.
 */
#pragma once
#include "steam_art.hpp"
#include <filesystem>
namespace rse::art {
/// Возвращает подпись источника для выбора издания.
const wchar_t* catalogName(Catalog source);
/// Объединяет доступные каталоги и поднимает точные совпадения.
std::vector<Match> searchCatalogs(const std::wstring& title);
/// Загружает иллюстрации и текст выбранного издания. Ошибки сети получает панель.
Pictures catalogPictures(const Match& item,const std::filesystem::path& base,const std::wstring& language);
}
