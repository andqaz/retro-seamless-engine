/**
 * Распознавание класса сетки в общей позе привязки, без путей и имён.
 * Адаптер передаёт исходную геометрию в единой системе координат Z вверх.
 * Только уверенные оценки допускают специальное изменение формы.
 */
#pragma once
#include "skin.hpp"

namespace rse::skin {
enum class Kind { Human, Animal, Plant, Rigid, Unknown };
struct Profile {
    Kind kind=Kind::Unknown;
    float confidence{};
    float bottom{},height{};
};
/// Оценивает тип модели по пропорциям, связности граней и распределению весов.
Profile classifySurface(const Surface& surface,unsigned bones);
/// Выбирает дополнительные общие середины рёбер у отдельных листовых пластин.
bool prepareBlades(const Surface& source,size_t budget,Result& result,std::vector<Vec>& offsets);
/// Уточняет мягкие области с ограничением по локальной длине рёбер, до проверки поз.
void shapeOrganic(Surface& bind,const Profile& profile);
/// Корректирует объём частей по костям, оставляя суставы и открытые края неподвижными.
void adjustRegions(Surface& bind,const Profile& profile);
}
