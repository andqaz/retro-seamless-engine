/**
 * Сортировка по нижней границе и двусторонний тест ребро-треугольник.
 * Разделяет код проверки с консольным тестом mesh_contacts.
 */
#include "contacts.hpp"
namespace rse::skin {
namespace {

struct Box {
  Vec lo, hi;
  unsigned index;
};
bool pierce(Vec a, Vec b, Vec p, Vec q, Vec r) {
  auto ray = b - a, e = q - p, f = r - p, h = cross(ray, f);
  double det = dot(e, h);
  if (std::abs(det) < 1.e-7 * length(e) * length(h) || !det)
    return false;
  auto s = a - p;
  double u = dot(s, h) / det;
  const double eps = 1.e-5;
  if (u <= eps || u >= 1 - eps)
    return false;
  auto k = cross(s, e);
  double v = dot(ray, k) / det, t = dot(f, k) / det;
  return v > eps && u + v < 1 - eps && t > eps && t < 1 - eps;
}
} // namespace

Contacts intersections(const std::vector<Tri> &faces,
                       const std::vector<Vec> &p) {
  std::vector<Box> boxes;
  for (unsigned i = 0; i < faces.size(); ++i) {
    auto f = faces[i];
    Vec lo = p[f[0]], hi = lo;
    for (auto j : f) {
      Vec a = p[j];
      lo = {std::min(lo.x, a.x), std::min(lo.y, a.y), std::min(lo.z, a.z)};
      hi = {std::max(hi.x, a.x), std::max(hi.y, a.y), std::max(hi.z, a.z)};
    }
    boxes.push_back({lo, hi, i});
  }
  std::sort(boxes.begin(), boxes.end(),
            [](auto &a, auto &b) { return a.lo.z < b.lo.z; });
  Contacts hits;
  for (size_t i = 0; i < boxes.size(); ++i) {
    auto &a = boxes[i];
    for (size_t j = i + 1; j < boxes.size() && boxes[j].lo.z <= a.hi.z; ++j) {
      auto &b = boxes[j];
      if (a.lo.x > b.hi.x || b.lo.x > a.hi.x || a.lo.y > b.hi.y ||
          b.lo.y > a.hi.y)
        continue;
      auto x = faces[a.index], y = faces[b.index];
      bool shared = false;
      for (auto u : x)
        for (auto v : y)
          shared |= u == v;
      if (shared)
        continue;
      for (int k = 0; k < 3; ++k)
        if (pierce(p[x[k]], p[x[(k + 1) % 3]], p[y[0]], p[y[1]], p[y[2]]) ||
            pierce(p[y[k]], p[y[(k + 1) % 3]], p[x[0]], p[x[1]], p[x[2]])) {
          hits.push_back(std::minmax(a.index, b.index));
          break;
        }
    }
  }
  return hits;
}
} // namespace rse::skin
