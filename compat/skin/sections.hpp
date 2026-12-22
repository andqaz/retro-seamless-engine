/**
 * Поиск вытянутых участков по топологии и длинам рёбер в последовательности.
 * Номера колец и граней относятся к исходной сетке до сглаживания.
 */
#pragma once
#include "reconstruction.hpp"

namespace rse::skin {
/// Неразветвлённая полоса треугольников между двумя замкнутыми сечениями.
struct Section {
  std::array<std::vector<unsigned>, 2> ends;
  std::vector<unsigned> faces;
};
/// Находит участки с двумя торцами и устойчивым соотношением высоты и радиуса.
std::vector<Section> findSections(const Sequence &input);
/// Подбирает зоны по траекториям. При недостаточном числе ориентиров оставляет сетку прежней.
bool fitProportions(const Sequence& src,const Sequence& dst,std::vector<std::vector<Vec>>& trial);
/// Восстанавливает объём между торцами на двухуровневой сетке.
/// Сохраняет исходные суставы и откатывает небезопасные смещения.
void restoreSections(const Sequence &input, Sequence &result);
} // namespace rse::skin
