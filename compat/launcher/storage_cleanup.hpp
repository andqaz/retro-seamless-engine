/**
 * Очистка прерванных операций RSE. Не затрагивает опубликованные кадры,
 * историю профилей, журналы отката и каталоги установленных игр.
 */
#pragma once
#include <filesystem>
namespace rse {
/// Удаляет только известные временные файлы старше суток. Возвращает их число.
unsigned clearTemporaryFiles(const std::filesystem::path& data);
}
