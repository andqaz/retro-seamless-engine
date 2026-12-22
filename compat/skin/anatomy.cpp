/**
 * Восстанавливает округлое сечение и плавное расширение между суставами.
 * Использует единые координаты вдоль участка для всех кадров и проверяет
 * допустимость изменений в ключевых и промежуточных положениях.
 */
#include "contacts.hpp"
#include "sections.hpp"
#include <execution>
#include <numeric>

namespace rse::skin {
namespace {
using Pose = std::vector<Vec>;
using Levels = std::map<unsigned, unsigned>;

// Порядок дочерних граней задан topology(). Барицентрические метки 0..4
// позволяют найти три внутренних кольца без повторной привязки в каждой позе.
void levels(const std::vector<Tri> &faces, size_t start, unsigned count,
            std::array<unsigned, 3> values, Levels &out) {
  if (count == 1) {
    for (int k = 0; k < 3; ++k) {
      auto [it, added] = out.emplace(faces.at(start)[k], values[k]);
      check(added || it->second == values[k]);
    }
    return;
  }
  std::array<unsigned, 3> mid{};
  for (int k = 0; k < 3; ++k)
    mid[k] = (values[k] + values[(k + 1) % 3]) / 2;
  for (int k = 0; k < 3; ++k)
    levels(faces, start + k * (count / 4), count / 4,
           {values[k], mid[k], mid[(k + 2) % 3]}, out);
  levels(faces, start + 3 * (count / 4), count / 4, mid, out);
}

Vec centerOf(const Pose &pose, const std::vector<unsigned> &ring) {
  Vec center{};
  for (auto v : ring)
    center = center + pose[v];
  return center * (1.f / float(ring.size()));
}
Vec radial(Vec p, Vec axis) { return p - axis * dot(p, axis); }
float radius(const Pose &pose, const std::vector<unsigned> &ring, Vec center,
             Vec axis) {
  float sum = 0;
  for (auto v : ring)
    sum += length(radial(pose[v] - center, axis));
  return sum / float(ring.size());
}

void shape(const Section &section, const Levels &marks, const Pose &original,
           Pose &pose) {
  auto a = centerOf(original, section.ends[0]),
       b = centerOf(original, section.ends[1]);
  auto axis = unit(b - a);
  auto ra = radius(original, section.ends[0], a, axis),
       rb = radius(original, section.ends[1], b, axis);
  const float ratio = length(b - a) / std::max({ra, rb, 1.e-6f});
  const float confidence = std::clamp((ratio - .9f) / .6f, 0.f, 1.f);
  if (!confidence)
    return;
  for (auto [v, k] : marks) {
    if (!k || k == 4)
      continue;
    float t = k * .25f;
    auto ray = radial(pose[v] - (a + (b - a) * t), axis);
    float r = ra + (rb - ra) * t;
    // Пик толщины слегка смещён к более широкому торцу.
    float profile = 4.f * t * (1.f - t);
    float taper = (rb - ra) / std::max(ra + rb, 1.e-6f);
    float target = r * (.85f + profile * (.14f + .22f * taper * (t - .5f)));
    float d = length(ray);
    if (d < 1.e-6f)
      continue;
    float change = std::clamp((target - d) * .80f, -.10f * r, .42f * r);
    pose[v] = pose[v] + ray * (confidence * change / std::max(d, .25f * r));
  }
}
Vec area(Vec a, Vec b, Vec c) { return cross(b - a, c - a); }
bool compatible(Vec old, Vec next) {
  const float scale = dot(old, old);
  return scale < 1.e-18f ||
         (dot(old, next) > .18f * scale &&
          dot(old, next) > .32f * std::sqrt(scale * dot(next, next)));
}
} // namespace

void restoreSections(const Sequence &input, Sequence &result) {
  auto sections = findSections(input);
  auto trial = result.poses;
  std::vector<unsigned> affected;
  for (auto &section : sections) {
    Levels marks;
    const auto &end = section.ends[0];
    for (auto i : section.faces) {
      std::array<unsigned, 3> values{};
      for (int k = 0; k < 3; ++k)
        values[k] =
            std::find(end.begin(), end.end(), input.faces[i][k]) == end.end()
                ? 4
                : 0;
      levels(result.faces, i * 16ull, 16, values, marks);
      affected.push_back(i);
    }
    // Усредняем именно поправку, а не координаты. Кольца на торцах
    // остаются на месте даже при резком сгибании.
    std::map<unsigned, std::vector<unsigned>> neighbors;
    for (auto f : section.faces)
      for (unsigned j = 0; j < 16; ++j) {
        auto tri = result.faces[f * 16 + j];
        for (int k = 0; k < 3; ++k)
          if (marks.at(tri[k]) % 4)
            neighbors[tri[k]].push_back(tri[(k + 1) % 3]);
      }
    std::vector<Vec> updates;
    for (size_t i = 0; i < trial.size(); ++i) {
      shape(section, marks, input.poses[i], trial[i]);
      updates.clear();
      for (const auto &[v, adj] : neighbors) {
        Vec sum{};
        for (auto other : adj)
          sum = sum + (trial[i][other] - result.poses[i][other]);
        updates.push_back(result.poses[i][v] +
                          (trial[i][v] - result.poses[i][v]) * .7f +
                          sum * (.3f / float(adj.size())));
      }
      size_t j = 0;
      for (const auto &entry : neighbors)
        trial[i][entry.first] = updates[j++];
    }
  }
  if (fitProportions(input, result, trial)) {
    affected.resize(input.faces.size());
    for (unsigned i = 0; i < affected.size(); ++i)
      affected[i] = i;
  }
  if (affected.empty())
    return;
  // Сложное движение одной конечности не должно обнулять форму во всех позах.
  // Ограничиваем скорость изменения поправки во времени и вдоль соседних рёбер.
  const auto count = trial[0].size();
  std::vector<float> gain(trial.size() * count, 1.f);
  std::vector<bool> reduce(gain.size());
  auto at = [&](size_t i, unsigned v) {
    return result.poses[i][v] +
           (trial[i][v] - result.poses[i][v]) * gain[i * count + v];
  };
  std::vector<unsigned> ids(trial.size());
  std::iota(ids.begin(),ids.end(),0u);
  std::vector<Contacts> prior(trial.size()),added(trial.size());
  std::for_each(std::execution::par,ids.begin(),ids.end(),[&](unsigned i){
    prior[i]=intersections(result.faces,result.poses[i]);
    std::sort(prior[i].begin(),prior[i].end());
  });
  for (unsigned pass = 0; pass < 36; ++pass) {
    bool ok = true;
    std::fill(reduce.begin(), reduce.end(), false);
    for (size_t i = 0; i < trial.size(); ++i)
      for (int j = 0; j < (i ? motionSteps : 1); ++j) {
        auto prev = j ? i - 1 : i;
        auto blend = [&](const auto &poses, unsigned v) {
          return poses[i][v] +
                 (poses[prev][v] - poses[i][v]) * (float(j) / motionSteps);
        };
        auto proposed = [&](unsigned v) {
          return at(i, v) + (at(prev, v) - at(i, v)) * (float(j) / motionSteps);
        };
        for (auto f : affected) {
          auto q = input.faces[f];
          auto source = area(blend(input.poses, q[0]), blend(input.poses, q[1]),
                             blend(input.poses, q[2]));
          for (unsigned k = 0; k < 16; ++k) {
            auto face = result.faces[16 * f + k];
            auto next =
                area(proposed(face[0]), proposed(face[1]), proposed(face[2]));
            auto old =
                area(blend(result.poses, face[0]), blend(result.poses, face[1]),
                     blend(result.poses, face[2]));
            if (compatible(old, next) && dot(source, next) > 0)
              continue;
            for (auto v : face)
              for (auto t : {i, prev})
                if (gain[t * count + v] > 0 &&
                    length(trial[t][v] - result.poses[t][v]) > 0) {
                  reduce[t * count + v] = true;
                  ok = false;
                }
          }
        }
      }
    // Сравниваем те же грани при одинаковом числе вершин. Переход контакта
    // на соседнюю грань тоже считается новым пересечением.
    if (ok) {
      std::for_each(
          std::execution::par, ids.begin(), ids.end(), [&](unsigned i) {
            Pose candidate(count);
            for (unsigned v = 0; v < count; ++v)
              candidate[v] = at(i, v);
            added[i].clear();
            for (auto pair : intersections(result.faces, candidate))
              if (!std::binary_search(prior[i].begin(), prior[i].end(), pair))
                added[i].push_back(pair);
          });
      for (auto i : ids)
        for (auto [a, b] : added[i])
          for (auto f : {a, b})
            for (auto v : result.faces[f]) {
              reduce[i * count + v] = true;
              ok = false;
            }
    }
    if (ok) {
      for (size_t i = 0; i < trial.size(); ++i)
        for (unsigned v = 0; v < count; ++v)
          result.poses[i][v] = at(i, v);
      return;
    }
    for (size_t k = 0; k < gain.size(); ++k)
      if (reduce[k])
        gain[k] = pass >= 4 ? 0 : gain[k] * .55f;
    for (size_t i = 0; i < trial.size(); ++i)
      for (auto f : affected)
        for (unsigned k = 0; k < 16; ++k) {
          auto face = result.faces[16 * f + k];
          float low = 1;
          for (auto v : face)
            low = std::min(low, gain[i * count + v]);
          for (auto v : face)
            gain[i * count + v] = std::min(gain[i * count + v], low + .23f);
        }
    for (size_t k = count; k < gain.size(); ++k)
      gain[k] = std::min(gain[k], gain[k - count] + .12f);
    for (size_t k = gain.size(); k-- > count;)
      gain[k - count] = std::min(gain[k - count], gain[k] + .12f);
  }
  // Если локальное ослабление не сошлось, сохраняем проверенное сглаживание.
  return;
}
} // namespace rse::skin
