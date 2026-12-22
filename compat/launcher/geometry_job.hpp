/**
 * План локальной подготовки геометрии. Отделяет запуск фонового конвертера
 * от UI и запуска самой игры. Исходная папка не используется как место замены.
 */
#pragma once
#include "library.hpp"

namespace rse::geometry {
/// Пара путей, рабочий EXE и выбранный предел детализации одного запуска.
struct Job {
    std::filesystem::path source,dest,exe;
    int level{};
    bool gold{},sourceEngine{},worldLighting{};
};
/// Возвращает каталог контента Source. Пустой путь означает другой движок.
std::filesystem::path sourceContent(const Game& game);
/// Доступность подготовки отдельных файлов, независимо от обработки кадра.
bool supportsFiles(const Game& game);
/// Определяет отдельный каталог копии или мода. Пустой результат означает штатный запуск.
Job plan(const Game& game,const std::filesystem::path& root);
/// Ожидает завершения отдельного процесса в фоновом задании подготовки, сообщает об ошибках через HRESULT.
void build(const Job& job);
/// Читает сводные счётчики последней успешной обработки из каталога профиля.
std::wstring summary(const Job& job);
}
