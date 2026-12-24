/**
 * Сеанс счётчика FPS для одного игрового процесса. Лаунчер переключает PID
 * после выхода загрузчика. Поток останавливается до освобождения фильтра.
 */
#pragma once
#include <thread>
namespace rse {
class WindowEnhancer;
/// Управляет окном статистики без изменения файлов игры.
class FpsOverlay {
    unsigned current{};
    std::jthread worker;
public:
    /// Привязывает вывод к процессу игры. Повторный вызов с тем же PID ничего не меняет.
    void follow(unsigned pid,const WindowEnhancer& output,bool filtering);
    /// Закрывает окно и дожидается завершения потока.
    void stop();
};
}
