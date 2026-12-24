/**
 * Настройки движков для карточки WinUI и запуска игр из разных библиотек.
 * Неизвестные движки сохраняют собственную конфигурацию.
 */
#pragma once
#include "library.hpp"
namespace rse::native {
enum class Engine { Unknown, Emperor, Generals, Zero, PortableGL };
/// Определяет движок по профилю или установленным файлам без запуска игры.
Engine identify(const Game& game);
/// Возвращает число выборок MSAA для подготовленных OpenGL-движков.
int samples(const Game& game);
/// Применяет размер и качество перед запуском. Ошибки записи передаются лаунчеру.
void apply(const Game& game,const std::filesystem::path& folder);
}
