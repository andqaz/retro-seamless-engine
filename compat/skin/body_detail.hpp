/**
 * Локальное уточнение сетки людей в позе привязки Studio.
 * Строит нейтральное разбиение с общими рёбрами и возвращает отдельно
 * смещения в пространстве костей для контроля контактов адаптером.
 */
#pragma once
#include "object_profile.hpp"
#include "studio_pose.hpp"

namespace rse::skin {
/// Проверяет наличие опорной пары ног и центральной головы у базовой сборки.
bool uprightBody(const Surface& bind,const Profile& profile);
/// Возвращает нейтральные дочерние грани и вектор поправок для каждой точки.
/// Пустой результат означает, что безопасных рёбер нет или исчерпан бюджет.
Result detailBody(const Surface& local,const StudioPose& rest,const Profile& profile,
                  size_t budget,std::vector<Vec>& corrections);
/// Ограничивает отдельные пики после отката пересечений с кистями.
/// Перемещает вершины только к нейтральной сетке перед повторной проверкой.
void trimDetail(Surface& mesh,const std::vector<Vec>& original,const StudioPose& rest,const Profile& profile);
}
