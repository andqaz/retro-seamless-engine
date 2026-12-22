/**
 * Интерфейс автономной реконструкции треугольных поверхностей.
 * Все позы разделяют порядок вершин. Код не зависит от движка, осей и единиц.
 */
#pragma once
#include "skin.hpp"

namespace rse::skin {
/// Число долей интервала для контроля складок между ключами.
inline constexpr int motionSteps=8;
/// Координаты в пространстве модели после применения костей или морфинга.
struct Sequence {
  std::vector<Tri> faces;
  std::vector<std::vector<Vec>> poses;
};
/// Два уровня сглаживания с общей для всех поз защитой контуров.
/// При выходе за пределы входного формата или памяти бросает invalid_argument.
Sequence reconstruct(Sequence input, bool anatomy = true);
/// Читает RSG1 и создаёт новый файл результата. Отказывается перезаписывать
/// файлы.
void reconstructFile(const std::filesystem::path &input,
                     const std::filesystem::path &output, bool anatomy = true);
} // namespace rse::skin
