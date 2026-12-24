/**
 * Локальный кеш изображений и описаний GOG для карточки и списка игр.
 * Сетевое обновление выполняется в рабочем потоке панели оформления.
 */
#pragma once
#include <filesystem>
namespace rse::gog {
/// Возвращает каталог одного товара, отдельный от ресурсов Steam.
inline std::filesystem::path cache(const std::filesystem::path& base,unsigned id) {
    return base/L"user-data/compat/artwork"/(L"gog-"+std::to_wstring(id));
}
/// Заполняет отсутствующие файлы. Ошибки сети допускают повторную попытку.
bool fetch(const std::filesystem::path& base,unsigned id,const std::wstring& language,bool pictures);
}
