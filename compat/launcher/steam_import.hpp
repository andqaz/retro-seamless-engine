/**
 * Фоновый импорт оформления Steam в библиотеку RSE. Контроллер окна
 * опрашивает очередь без привязки к выбранной карточке.
 */
#pragma once
#include "steam_art.hpp"
#include <chrono>
#include <future>
#include <map>

class GameLibrary;

namespace rse::art {
/// Обрабатывает одну игру за раз. Обращается к библиотеке только в UI-потоке.
class SteamImport {
    using Clock=std::chrono::steady_clock;
    std::map<unsigned,Clock::time_point> retry;
    std::future<Pictures> pending;
    unsigned active{};
    bool commit(GameLibrary& library);
public:
    /// Возвращает AppID изменённой игры или ноль. Ошибки записи передаются вызывающему коду.
    unsigned poll(GameLibrary& library,unsigned selected);
};
}
