/**
 * Жизненный цикл оконного фильтра RSE. Лаунчер передаёт PID запущенной
 * игры и снимок профиля. Рабочий поток не обращается к объектам WinUI.
 */
#pragma once
#include <atomic>
#include <filesystem>
#include <thread>
#include <string>

namespace rse {
/// Настройки общего ядра в процентах, применяются на весь сеанс.
struct FrameOptions {
    int detail{},color{},edges{},recovery{},light{};
    bool split{};
    std::filesystem::path directory{};
    int surface{},glow{},atmosphere{},geometry{};
    bool borderless{};
    int reconstruction{};
    bool lumen2{};
    unsigned char localLights{}; // 1 — панель справа, 2 — панель снизу.
};
/// Сеанс захвата выбранного игрового окна, включая работу в фоне.
class WindowEnhancer {
    std::atomic<long> failure{};
    std::atomic<bool> visible{};
    std::atomic<unsigned> rate{};
    std::jthread worker;
    std::atomic<bool> requested{};
public:
    std::atomic<unsigned> frames{},saved{};
    std::atomic<unsigned> width{},height{};
    std::atomic<bool> saveError{},neural{};
    std::atomic<int> reconstruction{};
    /// Запрашивает пару на следующем полном кадре для теста или ручной проверки.
    void requestPair() { requested=true; }
    /// Запускает обработку до stop или уничтожения объекта.
    void start(unsigned pid,FrameOptions options);
    /// Останавливает вывод и дожидается освобождения ресурсов захвата.
    void stop();
    /// Возвращает состояние для отображения в панели графики.
    std::wstring status() const;
    ~WindowEnhancer() { stop(); }
};
}
