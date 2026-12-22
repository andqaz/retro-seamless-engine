/**
 * Журнал подготовки встроенных движков. Адреса файлов задаёт лаунчер,
 * а не содержимое архива. Откат доступен до следующего внешнего изменения.
 */
#pragma once
#include <filesystem>
#include <vector>
#include <string>
#include <winrt/base.h>

namespace rse {
/// Сохраняет исходные файлы перед настройкой игры. При ошибке подготовки
/// пытается отменить собственные записи до передачи управления игре.
class GameChanges {
    using Path=std::filesystem::path;
    Path folder,stage;
    std::vector<Path> targets;
    winrt::file_handle guard;
    bool preparing=false;
public:
    /// Создаёт снимок известных файлов профиля в каталоге данных RSE.
    GameChanges(const Path& data,const std::wstring& id);
    GameChanges(const GameChanges&)=delete;
    ~GameChanges();
    /// Фиксирует изменения до запуска процесса. Пустая запись не публикуется.
    void commit();
    /// Возвращает список последних записей в обратном порядке.
    static std::vector<std::wstring> history(const Path& data,const std::wstring& id);
    /// Возвращает число восстановленных файлов. При конфликте отменяет операцию.
    static unsigned undo(const Path& data,const std::wstring& id,const std::wstring& version);
};
/// Возвращает только известные пути движка и его сетевых настроек.
std::vector<std::filesystem::path> gameTargets(const std::filesystem::path& data,const std::wstring& id);
}
