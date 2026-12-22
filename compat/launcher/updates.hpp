/**
 * Контракт фоновой проверки релизов RSE. Панель WinUI получает только
 * проверенные метаданные и путь к загруженному установщику.
 */
#pragma once
#include <filesystem>
#include <string>

namespace rse::updates {
inline constexpr char current[]="1.0.1";
inline constexpr char publicKey[]="454353312000000065c9e1922b838a673eb2a2ce1bbd68fb6be2a4d0b8b6d8a3e31d7127eae6662b3668a890d28e2814f45a438f8ace5fd1b5f971b758d33391d7c82cc9245cfbb3";
/// Возвращает SHA-256 байтов загрузки в шестнадцатеричной записи. При ошибке CNG бросает исключение.
std::string sha256(const std::string& data);
/// Подписанные параметры релиза и локальный файл после загрузки.
struct Release {
    std::string version, digest;
    unsigned size{};
    std::filesystem::path setup;
};
/// Проверяет подпись и формат, отклоняет некорректный документ исключением.
Release parse(const std::string& manifest);
/// Сравнивает числовые компоненты двух версий, при ошибке формата бросает исключение.
bool newer(const std::string& candidate,const std::string& installed);
/// Получает последний стабильный релиз и при необходимости загружает его.
/// Ошибки сети, диска и подписи передаются в задачу панели настроек.
Release check(bool download);
/// Повторно проверяет файл и запускает установку с ожиданием выхода RSE.
/// При невозможности запуска бросает исключение.
void install(const Release& release,bool restart);
}
