/**
 * Оценка пропорций двуногой фигуры по траекториям в пространстве модели.
 * Требует вертикальной оси Z, которую задаёт импортёр. Границы зон общие
 * для всех поз, поэтому поднятая рука не превращается в часть головы.
 */
#include "sections.hpp"
#include <numeric>

namespace rse::skin {
namespace {
using Pose = std::vector<Vec>;
using Group = std::vector<unsigned>;
struct Profile {
  float height{};
  Group head, chest, waist;
  std::vector<Group> hands;
};
float quantile(std::vector<float> v, float fraction) {
  auto mid = v.begin() + size_t(float(v.size() - 1) * fraction);
  std::nth_element(v.begin(), mid, v.end());
  return *mid;
}
Vec center(const Pose &pose, const Group &group) {
  Vec sum{};
  for (auto v : group)
    sum = sum + pose[v];
  return sum * (1.f / float(group.size()));
}
std::vector<Group> islands(const std::vector<Group> &links,
                           const Group &subset) {
  std::vector<bool> active(links.size());
  for (auto i : subset)
    active[i] = true;
  std::vector<Group> result;
  for (auto i : subset)
    if (active[i]) {
      Group piece{i};
      active[i] = false;
      for (size_t k = 0; k < piece.size(); ++k)
        for (auto j : links[piece[k]])
          if (active[j]) {
            active[j] = false;
            piece.push_back(j);
          }
      if (piece.size() >= 3)
        result.push_back(std::move(piece));
    }
  std::stable_sort(result.begin(), result.end(),
                   [](auto &a, auto &b) { return a.size() > b.size(); });
  return result;
}
Profile measure(const Sequence &src) {
  if (src.poses.size() < 8)
    return {};
  std::vector<float> heights, floors;
  for (auto &pose : src.poses) {
    auto [low, high] = std::minmax_element(
        pose.begin(), pose.end(), [](Vec a, Vec b) { return a.z < b.z; });
    heights.push_back(high->z - low->z);
    floors.push_back(low->z);
  }
  Profile body;
  body.height = quantile(heights, .75f);
  if (body.height <= 1.e-6f)
    return {};
  Group standing;
  for (unsigned i = 0; i < heights.size(); ++i) {
    if (heights[i] < body.height * .87f)
      continue;
    auto lo = src.poses[i][0], hi = lo;
    for (auto p : src.poses[i]) {
      lo.x = std::min(lo.x, p.x);
      lo.y = std::min(lo.y, p.y);
      hi.x = std::max(hi.x, p.x);
      hi.y = std::max(hi.y, p.y);
    }
    if (heights[i] > 1.36f * std::max(hi.x - lo.x, hi.y - lo.y))
      standing.push_back(i);
  }
  if (standing.size() < 8 || standing.size() * 3 < src.poses.size())
    return {};
  const size_t n = src.poses[0].size();
  std::vector<Group> links(n);
  for (auto f : src.faces)
    for (unsigned k = 0; k < 3; ++k) {
      auto a = f[k], b = f[(k + 1) % 3];
      links[a].push_back(b);
      links[b].push_back(a);
    }
  Group feet, palms, top;
  for (unsigned v = 0; v < n; ++v) {
    std::vector<float> samples;
    for (auto t : standing)
      samples.push_back((src.poses[t][v].z - floors[t]) / body.height);
    float z = quantile(samples, .5f);
    const float mean = std::accumulate(samples.begin(), samples.end(), 0.f) /
                       float(samples.size());
    float variance = 0;
    for (auto h : samples)
      variance += (h - mean) * (h - mean);
    const float motion = std::sqrt(variance / float(samples.size()));
    if (z < .30f)
      feet.push_back(v);
    if (z > .865f)
      top.push_back(v);
    if (z > .33f && z < .86f && motion > .12f)
      palms.push_back(v);
    if (z > .68f && z < .85f && motion < .115f)
      body.chest.push_back(v);
    if (z > .45f && z < .63f && motion < .115f)
      body.waist.push_back(v);
  }
  auto legs = islands(links, feet), heads = islands(links, top);
  if (legs.size() < 2 || legs[0].size() > 2 * legs[1].size() || heads.empty() ||
      body.chest.size() < 3 || body.waist.size() < 3)
    return {};
  // Отбрасываем фрагменты торса, у которых основание шире таза.
  std::vector<float> widths;
  for (auto i : standing)
    widths.push_back(
        length(center(src.poses[i], legs[0]) - center(src.poses[i], legs[1])) /
        body.height);
  if (quantile(widths, .5f) > .60f)
    return {};
  body.head = heads[0];
  body.hands = islands(links, palms);
  if (body.hands.size() != 2 || body.hands[0].size() > 2 * body.hands[1].size())
    body.hands.clear();
  return body;
}

// Степень принадлежности новой точки вычисляется по родительским рёбрам.
std::vector<float> influence(const Sequence &src, const Sequence &dst,
                             const Group &group) {
  std::vector<float> weights(dst.poses[0].size());
  for (auto v : group)
    weights[v] = 1;
  for (unsigned stride : {16u, 4u})
    for (size_t j = 0; j < dst.faces.size(); j += stride) {
      Tri corners{};
      for (unsigned k = 0; k < 3; ++k)
        corners[k] = dst.faces[j + k * (stride / 4)][0];
      for (unsigned k = 0; k < 3; ++k) {
        // В дочернем треугольнике первый угол сохраняется, второй делит ребро.
        const auto child = j + k * (stride / 4);
        auto m = stride == 16 ? dst.faces[child + 1][0] : dst.faces[child][1];
        weights[m] =
            .5f * (weights[corners[k]] + weights[corners[(k + 1) % 3]]);
      }
    }
  check(src.faces.size() * 16 == dst.faces.size());
  return weights;
}
enum class Region { Head, Palm, Trunk };
void fit(const Sequence &src, const Sequence &dst, std::vector<Pose> &trial,
         const Profile &body, const Group &group, Region region) {
  const auto w = influence(src, dst, group);
  const float h = body.height;
  const bool trunk = region == Region::Trunk;
  const float radius = h * (trunk                    ? .123f
                            : region == Region::Head ? .068f
                                                     : .039f);
  for (size_t i = 0; i < trial.size(); ++i) {
    auto lo = src.poses[i].front(), hi = lo;
    for (auto q : src.poses[i]) {
      lo = {std::min(lo.x, q.x), std::min(lo.y, q.y), std::min(lo.z, q.z)};
      hi = {std::max(hi.x, q.x), std::max(hi.y, q.y), std::max(hi.z, q.z)};
    }
    const float span = std::max({hi.x - lo.x, hi.y - lo.y, hi.z - lo.z});
    auto c = center(src.poses[i], group);
    auto chest = center(src.poses[i], body.chest);
    auto waist = center(src.poses[i], body.waist);
    auto axis = unit(chest - waist);
    if (region == Region::Head)
      c = c - axis * (h * .013f);
    for (unsigned v = 0; v < w.size(); ++v) {
      if (w[v] <= .24f)
        continue;
      auto p = dst.poses[i][v];
      auto delta = p - c;
      auto axial = dot(delta, axis);
      auto ray = trunk ? delta - axis * axial : delta;
      float d = length(ray);
      if (d < radius * .12f || d > radius * 1.85f)
        continue;
      float target = radius;
      if (region == Region::Head)
        target *= 1.f + .19f * std::abs(axial) / d;
      if (trunk)
        target *= 1.f - .22f * std::clamp(-axial / (h * .20f), 0.f, 1.f);
      const float blend = std::clamp((w[v] - .24f) * 1.75f, 0.f, 1.f);
      float amount =
          std::clamp((target - d) * .62f, -.08f * radius, .36f * radius);
      // Детальные кольца уже задают пропорции лица или одежды.
      float confidence = std::min(1.f, std::sqrt(24.f / float(group.size())));
      Vec move = ray * (amount * blend * confidence / d);
      if (v < src.poses[i].size()) {
        const float budget =
            std::max(0.f, .026f * span - length(trial[i][v] - src.poses[i][v]));
        move = move * std::min(1.f, budget / std::max(length(move), 1.e-8f));
      }
      trial[i][v] = trial[i][v] + move;
    }
  }
}
} // namespace
bool fitProportions(const Sequence &src, const Sequence &dst,
                    std::vector<Pose> &trial) {
  auto body = measure(src);
  if (!body.height)
    return false;
  fit(src, dst, trial, body, body.head, Region::Head);
  for (auto &hand : body.hands)
    fit(src, dst, trial, body, hand, Region::Palm);
  Group torso = body.chest;
  torso.insert(torso.end(), body.waist.begin(), body.waist.end());
  fit(src, dst, trial, body, torso, Region::Trunk);
  return true;
}
} // namespace rse::skin
