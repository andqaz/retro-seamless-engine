/**
 * Геометрическая реконструкция набора поз в RSESkin.
 * Разделяет рёбра один раз на уровень, сглаживает локальные кольца и
 * согласует допустимое смещение по всей последовательности до записи.
 */
#include "reconstruction.hpp"
#include "sections.hpp"
#include <set>

namespace rse::skin {
namespace {
using Pose = std::vector<Vec>;
struct Rule {
  unsigned a, b;
  std::vector<unsigned> nearPoints;
  float weight;
  float support{};
};
struct Plan {
  std::vector<Rule> rules;
  std::vector<Tri> faces;
};
Vec area(const Pose &p, Tri f) {
  return cross(p[f[1]] - p[f[0]], p[f[2]] - p[f[0]]);
}
Plan topology(const Sequence &input, bool finalPass) {
  Plan plan;
  const auto n = input.poses.front().size();
  std::map<Edge, unsigned> ids;
  std::vector<std::set<unsigned>> rings(n);
  for (unsigned i = 0; i < n; ++i)
    plan.rules.push_back({i, i, {}, 0});
  for (auto f : input.faces) {
    Tri mid{};
    for (unsigned j = 0; j < 3; ++j) {
      auto a = f[j], b = f[(j + 1) % 3];
      check(a < n && b < n && a != b);
      rings[a].insert(b);
      rings[b].insert(a);
      auto [it, created] =
          ids.emplace(std::minmax(a, b), unsigned(plan.rules.size()));
      if (created)
        plan.rules.push_back({a, b, {}, 0});
      mid[j] = it->second;
      plan.rules[it->second].nearPoints.push_back(f[(j + 2) % 3]);
    }
    for (int j = 0; j < 3; ++j)
      plan.faces.push_back({f[j], mid[j], mid[(j + 2) % 3]});
    plan.faces.push_back(mid);
  }
  for (unsigned i = 0; i < n; ++i) {
    auto &r = plan.rules[i];
    r.nearPoints.assign(rings[i].begin(), rings[i].end());
    if (rings[i].size() >= 3 && rings[i].size() <= 32)
      r.weight = finalPass ? .32f : .38f;
  }
  for (size_t i = n; i < plan.rules.size(); ++i) {
    auto &r = plan.rules[i];
    // Не стягиваем открытые края, разрывы материалов и неманифолдные стыки.
    if (r.nearPoints.size() != 2 || r.nearPoints[0] == r.nearPoints[1]) {
      plan.rules[r.a].weight = plan.rules[r.b].weight = 0;
      continue;
    }
    // Устойчивый прямой угол в каждой позе характерен для жёстких деталей.
    // Проверяем обе прилегающие плоскости без привязки к мировым осям.
    const bool corner =
        std::all_of(input.poses.begin(), input.poses.end(), [&](const Pose &p) {
          const auto axis = p[r.b] - p[r.a];
          const auto u = unit(cross(axis, p[r.nearPoints[0]] - p[r.a]));
          const auto v = unit(cross(axis, p[r.nearPoints[1]] - p[r.a]));
          return length(u) > .99f && length(v) > .99f &&
                 std::abs(dot(u, v)) < .025f;
        });
    if (corner) {
      plan.rules[r.a].weight = plan.rules[r.b].weight = 0;
      continue;
    }
    r.weight = .16f;
    r.support = finalPass ? .035f : .17f;
  }
  for (size_t i = n; i < plan.rules.size(); ++i) {
    auto &r = plan.rules[i];
    if (!plan.rules[r.a].weight && !plan.rules[r.b].weight)
      r.weight = 0;
  }
  return plan;
}
Vec ringOffset(const Pose &source, const Rule &rule) {
  auto center = (source[rule.a] + source[rule.b]) * .5f;
  Vec sum{};
  for (auto j : rule.nearPoints)
    sum = sum + (source[j] - center);
  return sum * (1.f / float(rule.nearPoints.size()));
}
// Отрицательная доля смещения соседей удерживает объём узких частей.
// Коэффициенты зависят от топологии, поэтому при смене позы не скачут.
Vec offset(const Pose &source, const Plan &plan, const Rule &rule) {
  auto delta = ringOffset(source, rule) * rule.weight;
  if (rule.support > 0) {
    auto &a = plan.rules[rule.a];
    auto &b = plan.rules[rule.b];
    if (!a.nearPoints.empty() && !b.nearPoints.empty())
      delta = delta - (ringOffset(source, a) + ringOffset(source, b)) *
                          (rule.support * .5f);
  }
  return delta;
}
// Предел перемещения зависит от самого тонкого участка во всех позах.
// Это удерживает концы рук и ног и не позволяет большим граням стянуть сустав.
void limitOffsets(const Sequence &input, Plan &plan, float fraction) {
  for (const auto &pose : input.poses) {
    Vec lo = pose.front(), hi = lo;
    for (auto p : pose) {
      lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)};
      hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)};
    }
    const auto box = hi - lo;
    const float cap = fraction * std::max({box.x, box.y, box.z});
    for (auto &r : plan.rules) {
      if (!r.weight)
        continue;
      const auto center = (pose[r.a] + pose[r.b]) * .5f;
      float limit = cap;
      for (auto j : r.nearPoints) {
        auto delta = pose[j] - center;
        limit = std::min(limit, .28f * length(delta));
      }
      const float distance = length(offset(pose, plan, r));
      if (distance > limit && distance > 1.e-7f) {
        r.weight *= limit / distance;
        r.support *= limit / distance;
      }
    }
  }
}
Pose evaluate(const Pose &source, const Plan &plan) {
  Pose result;
  result.reserve(plan.rules.size());
  for (auto &r : plan.rules) {
    auto center = (source[r.a] + source[r.b]) * .5f;
    Vec delta = r.weight > 0 ? offset(source, plan, r) : Vec{};
    result.push_back(center + delta);
  }
  return result;
}
Sequence subdivide(const Sequence &input, float cap, bool finalPass) {
  auto plan = topology(input, finalPass);
  limitOffsets(input, plan, cap);
  check(plan.rules.size() * input.poses.size() <= 16000000);
  Sequence output;
  std::vector<bool> unsafe(plan.rules.size());
  auto interpolate = [](const Pose &a, const Pose &b, float t, Pose &dst) {
    dst.resize(a.size());
    for (size_t i = 0; i < a.size(); ++i)
      dst[i] = a[i] * (1.f - t) + b[i] * t;
  };
  Pose between, refined;
  for (unsigned attempt = 0; attempt <= 18; ++attempt) {
    std::fill(unsafe.begin(), unsafe.end(), false);
    output.poses.clear();
    bool ok = true;
    for (auto &pose : input.poses) {
      auto &dst = output.poses.emplace_back(evaluate(pose, plan));
      auto inspect = [&](const Pose &original, const Pose &candidate) {
        for (size_t i = 0; i < input.faces.size(); ++i) {
          const auto base = area(original, input.faces[i]);
          const float scale = dot(base, base);
          for (size_t j = i * 4; j < i * 4 + 4; ++j) {
            auto face = plan.faces[j];
            auto normal = area(candidate, face);
            auto product = dot(base, normal);
            // Сохраняем знак, площадь и угол к исходной грани.
            if (scale > 1.e-20f && product > .075f * scale &&
                product < .55f * scale &&
                product > .75f * std::sqrt(scale * dot(normal, normal)))
              continue;
            for (auto v : face)
              if (plan.rules[v].weight > 0) {
                unsafe[v] = true;
                ok = false;
              }
          }
        }
      };
      inspect(pose, dst);
      // Узкие треугольники могут вывернуться между корректными ключами.
      const auto index = output.poses.size() - 1;
      if (index)
        for (int step=1;step<motionSteps;++step) {
          const float t=float(step)/motionSteps;
          interpolate(input.poses[index - 1], pose, t, between);
          interpolate(output.poses[index - 1], dst, t, refined);
          inspect(between, refined);
        }
    }
    if (ok) {
      output.faces = std::move(plan.faces);
      return output;
    }
    for (size_t i = 0; i < unsafe.size(); ++i) {
      if (!unsafe[i])
        continue;
      const float factor = attempt >= 2 ? 0.f : .45f;
      plan.rules[i].weight *= factor;
      plan.rules[i].support *= factor;
    }
  }
  throw std::invalid_argument("Unstable sequence");
}
} // namespace

Sequence reconstruct(Sequence input, bool anatomy) {
  check(!input.faces.empty() && !input.poses.empty() &&
        input.faces.size() <= 60000);
  for (auto &pose : input.poses) {
    check(!pose.empty() && pose.size() == input.poses.front().size() &&
          pose.size() <= 100000);
    for (auto p : pose)
      check(length(p) < 1.e6f);
  }
  auto first = subdivide(input, .018f, false);
  auto result = subdivide(first, .008f, true);
  if (anatomy)
    restoreSections(input, result);
  return result;
}
} // namespace rse::skin
