/**
 * Топологический анализ RSG1. Соединяет вытянутые треугольники
 * по продольным рёбрам, исключая открытые швы и разветвления.
 */
#include "sections.hpp"
#include <set>

namespace rse::skin {
namespace {
float medianLength(const Sequence &seq, Edge e) {
  std::vector<float> sizes;
  sizes.reserve(seq.poses.size());
  for (auto &pose : seq.poses)
    sizes.push_back(length(pose[e.first] - pose[e.second]));
  auto it = sizes.begin() + sizes.size() / 2;
  std::nth_element(sizes.begin(), it, sizes.end());
  return *it;
}
bool closeRings(Section &s, const std::vector<Edge> &ends,
                const Sequence &input) {
  std::map<unsigned, std::set<unsigned>> graph;
  for (auto f : s.faces) {
    auto [a, b] = ends[f];
    graph[a].insert(b);
    graph[b].insert(a);
  }
  if (graph.size() != s.faces.size())
    return false;
  for (auto &[id, neighbors] : graph)
    if (neighbors.size() != 2)
      return false;
  for (auto &end : s.ends) {
    if (graph.empty())
      return false;
    std::vector<unsigned> stack{graph.begin()->first};
    while (!stack.empty()) {
      auto v = stack.back();
      stack.pop_back();
      auto node = graph.extract(v);
      if (!node)
        continue;
      end.push_back(v);
      for (auto n : node.mapped())
        stack.push_back(n);
    }
    if (end.size() < 3 || end.size() > 8)
      return false;
  }
  if (!graph.empty())
    return false;
  std::set<unsigned> first(s.ends[0].begin(), s.ends[0].end());
  for (auto f : s.faces) {
    int count = 0;
    for (auto i : input.faces[f])
      count += first.contains(i);
    if (!count || count == 3)
      return false;
  }
  return true;
}
bool articulated(const Section &section, const Sequence &input,
                 const std::vector<Vec> &centers) {
  unsigned valid = 0;
  float smallest = 1.e30f, largest = 0;
  size_t sample = 0;
  for (const auto &pose : input.poses) {
    Vec axis{};
    float radius = 0;
    for (const auto &end : section.ends) {
      Vec center{};
      for (auto i : end)
        center = center + pose[i];
      center = center * (1.f / float(end.size()));
      axis = center - axis;
      float r = 0;
      for (auto i : end)
        r += length(pose[i] - center);
      radius = std::max(radius, r / float(end.size()));
    }
    float h = length(axis);
    if (h > 1.5f * radius && h < 7.f * radius)
      ++valid;
    // Сравнение с центром модели устойчиво к перемещению всей сцены.
    const auto center = centers[sample++];
    const float d = length(pose[section.ends[0].front()] - center);
    smallest = std::min(smallest, d);
    largest = std::max(largest, d);
  }
  return valid * 4 >= input.poses.size() * 3 &&
         largest - smallest > .01f * largest;
}
} // namespace
std::vector<Section> findSections(const Sequence &input) {
  std::vector<Section> result;
  if (input.poses.size() < 2)
    return result;
  std::vector<Vec> centers;
  for (const auto &pose : input.poses) {
    Vec sum{};
    for (auto p : pose)
      sum = sum + p;
    centers.push_back(sum * (1.f / float(pose.size())));
  }
  std::map<Edge, float> lengths;
  std::map<Edge, std::vector<unsigned>> links;
  std::vector<Edge> ends(input.faces.size());
  std::vector<bool> seen(input.faces.size(), true);
  for (unsigned i = 0; i < input.faces.size(); ++i) {
    auto t = input.faces[i];
    std::array<std::pair<float, Edge>, 3> sorted{};
    for (unsigned j = 0; j < 3; ++j) {
      Edge e = std::minmax(t[j], t[(j + 1) % 3]);
      auto [it, added] = lengths.try_emplace(e);
      if (added)
        it->second = medianLength(input, e);
      sorted[j] = {it->second, e};
    }
    std::sort(sorted.begin(), sorted.end());
    if (sorted[1].first <= 1.03f * sorted[0].first)
      continue;
    ends[i] = sorted[0].second;
    seen[i] = false;
    for (unsigned j : {1u, 2u})
      links[sorted[j].second].push_back(i);
  }
  for (unsigned i = 0; i < seen.size(); ++i) {
    if (seen[i])
      continue;
    Section s;
    bool closed = true;
    std::vector<unsigned> queue{i};
    while (!queue.empty()) {
      auto f = queue.back();
      queue.pop_back();
      if (seen[f])
        continue;
      seen[f] = true;
      s.faces.push_back(f);
      auto t = input.faces[f];
      for (unsigned j = 0; j < 3; ++j) {
        Edge e = std::minmax(t[j], t[(j + 1) % 3]);
        if (e == ends[f])
          continue;
        auto &incident = links.at(e);
        if (incident.size() != 2) {
          closed = false;
          continue;
        }
        for (auto other : incident)
          if (!seen[other])
            queue.push_back(other);
      }
    }
    if (closed && s.faces.size() >= 6 && s.faces.size() <= 16 &&
        closeRings(s, ends, input) && articulated(s, input, centers))
      result.push_back(std::move(s));
  }
  return result;
}
} // namespace rse::skin
