/**
 * Анализ замкнутых ободов декоративных BSP-объектов.
 * Обрабатывает выпуклые горизонтальные сечения и боковые полосы,
 * согласуя координаты общей дуги на соседних гранях.
 */
#pragma once
#include "skin.hpp"
namespace rse::skin::brush {
using Polygon=std::vector<Vec>;
/// Возвращает разбиения граней модели. Пустой список означает исходную грань.
std::vector<std::vector<Polygon>> roundBrush(const std::vector<Polygon>& faces);
}