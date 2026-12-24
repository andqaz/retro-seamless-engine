/**
 * Описание установленных приложений Steam для панели импорта RSE.
 * Источник данных — локальные манифесты библиотек, без чтения профилей аккаунта.
 */
#pragma once
#include "display_modes.hpp"
#include <filesystem>
#include <string>
#include <vector>

namespace rse::steam {
/// Идентификатор позволяет различать игры с одним каталогом, например Half-Life и CS.
struct Entry {
    unsigned appId{};
    std::wstring title;
    std::filesystem::path folder;
};
/// Пути к локальным ресурсам Steam. Отсутствующие позиции остаются пустыми.
struct CachedArt { std::filesystem::path cover,hero,icon,header; };
/// Находит изображения старого и нового форматов кэша для заданного AppID.
CachedArt cachedArt(unsigned appId,std::filesystem::path cache={});
/// Находит уже загруженный клиентом баннер, не обращаясь к сети.
std::filesystem::path artwork(unsigned appId,bool banner=false);
/// Возвращает завершённые установки. Явный путь нужен для проверки на тестовых данных.
std::vector<Entry> installed(std::filesystem::path root={});
/// Проверяет соответствие пути профиля локальному манифесту Steam по AppID.
bool matchesInstallation(unsigned id,const std::filesystem::path& folder);
/// Формирует только допустимые параметры движка. Ноль оставляет размер окна игре.
std::wstring options(unsigned id,bool filter,int width,int height,int fps,bool showcase=false,ScreenMode mode=ScreenMode::Automatic);
/// Проверяет актуальный манифест перед передачей запуска клиенту. Ошибки передаются через HRESULT.
void launch(unsigned id,const std::filesystem::path& folder,bool windowFilter,int width,int height,int fps,bool showcase=false,bool studio=false,bool effects=false,ScreenMode mode=ScreenMode::Automatic);
}
