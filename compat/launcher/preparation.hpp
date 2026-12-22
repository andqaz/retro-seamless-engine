/**
 * Нативное распознавание локальных установок и публикация изолированных
 * рабочих копий. Не загружает ПО и не записывает файлы в исходную игру.
 */
#pragma once
#include <atomic>
#include <filesystem>
#include <string>
#include <vector>

namespace rse {
/// Результат проверки выбранного EXE и обязательных данных движка.
struct Installation {
    std::wstring id;
    std::filesystem::path source,exe;
    std::wstring issue;
    bool ready() const {return !id.empty() && issue.empty();}
};
/// Имя запускаемого файла в изолированной установке.
std::filesystem::path preparedExecutable(std::wstring_view id);
/// Проверяет локальный EXE без запуска. Для неизвестной игры возвращает пустой id.
Installation detectInstallation(const std::filesystem::path& exe);
/// Определяет, принадлежит ли рабочая копия выбранной установке.
bool sameInstallation(const std::filesystem::path& folder,const std::filesystem::path& exe);
/// Описывает отсутствующие необязательные пакеты для текущего набора эффектов.
std::wstring missingPacks(const std::filesystem::path& folder,std::wstring_view id,bool mesh,bool skins,bool world);
/// Возвращает наибольший готовый поднабор запрошенных пакетов (1 — модели, 2 — облики, 4 — окружение).
unsigned availablePacks(const std::filesystem::path& folder,std::wstring_view id,bool mesh,bool skins,bool world);
/// Выбирает каталог комбинации пакетов при запуске Quake II и III.
std::wstring packFolder(bool mesh,bool skins,bool world);
/// Пара имён исходного и целевого модуля RSE.
using ModulePair=std::pair<std::wstring,std::wstring>;
std::vector<ModulePair> gameModules(std::wstring_view id);
/// Устанавливает только необходимые модули в уже изолированную папку.
void deployModules(std::wstring_view id,const std::filesystem::path& modules,const std::filesystem::path& dir);
/// Прогресс фоновой подготовки. Отмена проверяется в том числе внутри копирования.
struct CopyProgress {
    std::atomic<bool> cancel{},buildingModels{};
    bool modelsOnly{};
    unsigned models{};
    std::atomic<unsigned long long> total{},done{};
};
/// Создаёт пакет и комбинации в подготовленной копии без запуска игры.
void prepareModels(const std::filesystem::path& folder,bool md3,CopyProgress& progress);
/// Публикует полностью проверенную копию или возвращает ошибку, не заменяя существующую.
void prepareInstallation(const Installation& source,const std::filesystem::path& data,
                         const std::filesystem::path& modules,CopyProgress& progress);
}
