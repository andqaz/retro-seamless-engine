/**
 * Файловая транзакция библиотеки RSE. Владеет снимком прочитанных байтов
 * и проверяет его под блокировкой перед каждой заменой settings.json.
 */
#pragma once
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace rse {
/// Изолирует историю профилей от игровых файлов, снимков и сохранений.
class ProfileStore {
    std::filesystem::path file;
    mutable std::optional<std::string> previous;
    bool readable=false;
public:
    /// Привязывает хранилище к одному каталогу пользовательских данных.
    explicit ProfileStore(const std::filesystem::path& root);
    /// Читает исходные байты. Отсутствие файла отличается от ошибки доступа.
    const std::optional<std::string>& open();
    /// Возвращает имена от новых к старым, без путей за пределами архива.
    std::vector<std::wstring> list() const;
    /// Читает выбранную копию только из каталога истории.
    std::string readBackup(const std::wstring& name) const;
    /// Сохраняет ручную копию. Отказывает при конфликте с другой сессией.
    void backup(const std::string& bytes) const;
    /// Атомарно заменяет текущий файл, предварительно сохраняя прежние данные.
    void commit(std::string bytes,const wchar_t* category) const;
};
}
