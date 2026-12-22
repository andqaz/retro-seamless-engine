/**
 * Слой SDL3 для опроса геймпада и нормализации осей.
 * Привязка к активной игре выполняется в camera.cpp.
 */
#pragma once
#include "bindings.hpp"
#include <cstdint>

struct SDL_Gamepad;
namespace rse {
/// Снимок одного контроллера. Оси возвращаются в диапазоне от −1 до 1.
struct PadFrame {
    bool sony{};
    std::array<bool,Count> pressed{};
    double x{},y{};
};
/// Инициализирует поддержку контроллеров в основном потоке Windows.
bool initPads();
/// Возвращает имя первого совместимого контроллера или описание ошибки.
std::wstring padStatus();
/// Открывает геймпад по требованию и повторно ищет его после отключения.
class Gamepad {
    SDL_Gamepad* handle{};
    uint64_t nextScan{};
public:
    Gamepad()=default;
    Gamepad(const Gamepad&)=delete;
    Gamepad& operator=(const Gamepad&)=delete;
    ~Gamepad();
    /// Читает кнопки и применяет радиальную мёртвую зону к правому стику.
    PadFrame read(int deadzone);
};
}
