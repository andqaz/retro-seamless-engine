/**
 * Автономная проверка пересечений поверхностей RSG1 для стенда.
 * Сортирует грани по нижней границе, затем ищет пробой внутренней части
 * треугольника ребром. Общие вершины, касания и копланарные пары исключены.
 */
#include "../skin/contacts.hpp"
#include "../skin/reconstruction.hpp"
#include <execution>
#include <fstream>
#include <iostream>
#include <numeric>
using namespace rse::skin;
/// Выводит номер позы и пару пересекающихся граней для каждой найденной
/// коллизии.
int wmain(int argc, wchar_t **argv) {
  if (argc != 2)
    return 2;
  std::ifstream file(argv[1], std::ios::binary);
  unsigned h[4]{};
  if (!file.read(reinterpret_cast<char *>(h), 16) || h[0] != 0x31475352 ||
      h[1] > 100000 || h[2] > 100000 || h[3] > 8192 ||
      uint64_t(h[1]) * h[3] > 16000000)
    return 3;
  std::vector<Tri> faces(h[2]);
  if (!file.read(reinterpret_cast<char *>(faces.data()), 12ull * h[2]))
    return 4;
  for (auto t : faces)
    for (auto i : t)
      if (i >= h[1])
        return 5;
  std::vector<std::vector<Vec>> poses(h[3]);
  std::vector<Contacts> contacts(h[3]);
  std::vector<unsigned> ids(h[3]);
  std::iota(ids.begin(), ids.end(), 0u);
  for (auto &p : poses) {
    p.resize(h[1]);
    if (!file.read(reinterpret_cast<char *>(p.data()), 12ull * h[1]))
      return 6;
    for (auto v : p)
      if (!(length(v) < 1.e6f))
        return 7;
  }
  std::for_each(std::execution::par, ids.begin(), ids.end(), [&](unsigned i) {
    contacts[i] = intersections(faces, poses[i]);
  });
  for (auto i : ids)
    for (auto [a, b] : contacts[i])
      std::cout << i << " " << a << " " << b << "\n";
}
