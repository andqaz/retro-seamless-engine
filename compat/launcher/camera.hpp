/**
 * Жизненный цикл клавиш камеры RTS. Один поток обслуживает только
 * активную игру RSE и освобождает сочетания при потере фокуса.
 */
#pragma once
#include <thread>
#include "bindings.hpp"
#include <filesystem>

namespace rse {
/// Пока лаунчер открыт, преобразует WASD в команды прокрутки текущей стратегии.
class Camera {
    std::jthread worker;
public:
    /// Запускает профиль для заданного EXE и его игрового процесса в той же папке.
    void start(const std::filesystem::path& exe,const Layout& layout,bool shooter,bool scanCodes=false);
    /// Завершает обработку, отпуская зажатые направления.
    void stop() { worker={}; }
};
}
