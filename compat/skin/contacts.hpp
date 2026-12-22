/**
 * Поиск строгих пробоев треугольников для контроля реконструкции и стенда.
 * Общие вершины, касания и копланарные пары исключены из проверки.
 */
#pragma once
#include "skin.hpp"
namespace rse::skin {
using Contacts = std::vector<Edge>;
/// Возвращает пары граней с пересечением. Для проверенных индексов RSG1.
Contacts intersections(const std::vector<Tri> &faces,
                       const std::vector<Vec> &p);
} // namespace rse::skin
