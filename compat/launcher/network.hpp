/**
 * Сетевой профиль Win32. Интерфейс хранится по идентификатору Windows,
 * адрес заново определяется при запуске, включая адаптеры виртуальной LAN.
 */
#pragma once
#include <string>
#include <vector>
#include <filesystem>

namespace rse::net {
/// Пустой идентификатор оставляет выбор игре. Сервер используется только при явном подключении.
struct Profile {
    std::wstring adapter,server;
    bool join{};
    int port=27960;
};
/// Действующий IPv4 и отображаемое имя сетевого интерфейса.
struct Adapter {
    std::wstring id,label,ip;
};
/// Возвращает активные сетевые интерфейсы. Ошибки Windows передаются в виде hresult_error.
std::vector<Adapter> adapters();
/// Повторно проверяет доступность интерфейса перед запуском, не подменяя отключённый VPN.
std::wstring resolve(const Profile& profile);
/// Проверяет локальную двустороннюю передачу через UDP и доступность порта без рассылки.
std::wstring checkLocal(const Profile& profile,bool quake);
/// Формирует аргументы IPv4 и прямого подключения Quake III, проверяет имя и порт.
std::wstring quakeArgs(const Profile& profile,const std::wstring& address);
/// Применяет сетевые ключи при запуске и восстанавливает их при выборе Game default.
void configure(const std::wstring& game,const std::filesystem::path& dir,const std::wstring& address);
/// Обновляет только сетевые строки, сохраняя остальные байты и резервную копию.
void updateFile(const std::filesystem::path& file,bool generals,const std::wstring& address);
}
