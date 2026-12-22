/**
 * Общий интерфейс автономной подготовки скелетных сеток.
 * Адаптеры сохраняют данные движка, ядро работает с координатами,
 * треугольниками и идентичностью привязки к скелету.
 */
#pragma once
#include "../launcher/model_math.hpp"
#include <map>
#include <string>

namespace rse::skin {
using namespace mesh;
using Tri=std::array<unsigned,3>;
using Edge=std::pair<unsigned,unsigned>;
/// Один участок в пространстве привязки. Равные ключи означают равные веса.
struct Surface {
    std::vector<Vec> points;
    std::vector<uint64_t> weights;
    std::vector<Tri> faces;
};
/// Происхождение новых вершин и граней для переноса UV, материалов и нормалей.
struct Result {
    Surface mesh;
    std::vector<Edge> edges;
    std::vector<unsigned> parent;
    unsigned moved{};
};
/// Грань и номер её направленного ребра в исходном треугольнике.
struct Side {unsigned face,slot;};
/// Две стороны непограничного ребра и оценка кривизны для приоритета.
struct SplitEdge { Edge edge;Side first,second; Vec point; float gain; };
/// Возвращает середины дуг для подтверждённых поперечных сечений и их боковых граней.
std::map<Edge,Vec> roundEdges(const Surface& s);
/// Дополняет результат общими вершинами и индексами, проверяя ориентацию каждой грани.
void refine(const Surface& src,Result& out,const std::vector<SplitEdge>& candidates,size_t budget);
/// Пара до и после для локальной проверки. Записывается только по запросу.
struct Record { Surface before; Result after; std::string name; };
using Report=std::vector<Record>;
/// Вычисляет ограниченные поправки и до budget новых вершин. Не меняет вход.
Result smooth(const Surface& input,size_t budget);
/// Уточняет до budget общих рёбер, сохраняя исходные вершины. Проверяет индексы.
Result curved(const Surface& src,size_t budget);
/// Дописывает позы XBF с обновлённым шагом таблицы. Ошибка формата отменяет преобразование.
void writeMotion(Bytes& out,View motion,const Record& rec);
/// Создаёт отдельную копию BSP30 с уточнёнными декоративными моделями.
/// Пустой результат означает отсутствие подходящих граней. Счётчики в гранях BSP.
Bytes brushMap(View data,unsigned& before,unsigned& after);
/// Обрабатывает Studio MDL v10. Сохраняет последовательности и таблицы костей.
Bytes studio(View data,Report& report);
/// Обрабатывает OGF v4. Младшие уровни сохраняют исходную индексацию.
Bytes xray(View data,Report& report);
/// Уточняет совместимые W3D и переносит потоки вершин, граней и материалов.
Bytes westwood(View data,Report& report);
/// Обрабатывает пары KFS/SKD без переупорядочения весов.
Bytes remedy(View data,View weights,Report& report);
/// Записывает типизированное поле внутри уже выделенной области.
template<class T> void put(Bytes& data,size_t offset,const T& value) {
    check(offset<=data.size() && sizeof(T)<=data.size()-offset);
    std::memcpy(data.data()+offset,&value,sizeof(T));
}
}
