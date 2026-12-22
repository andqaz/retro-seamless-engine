/**
 * Контейнер обмена RSE. Хранит один документ и два необязательных изображения.
 * Использует ограниченный вариант ZIP Store без распаковки путей из архива.
 */
#pragma once
#include "model_data.hpp"
#include <string>

namespace rse::profiles {
/// Данные переносимого профиля, без локальных путей к ресурсам.
struct Archive {
    std::string json;
    mesh::Bytes cover,banner;
    /// Проверяет все записи, размеры, контрольные суммы и форматы изображений.
    static Archive open(const std::filesystem::path& file);
    /// Атомарно публикует готовый пакет или оставляет прежний файл без изменений.
    void save(const std::filesystem::path& file) const;
};
/// Читает ограниченный по размеру PNG или JPEG и проверяет декодирование WIC.
mesh::Bytes image(const std::filesystem::path& path);
/// Пишет проверенное изображение в локальное хранилище под уникальным именем.
std::wstring install(const std::filesystem::path& root,mesh::Bytes& bytes);
}
