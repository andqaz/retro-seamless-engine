/**
 * Двоичный обмен RSG1 между офлайн-стендом и ядром RSESkin.
 * Индексы и позы читаются из локального файла с ограничениями размеров.
 */
#include "reconstruction.hpp"
#include <fstream>

namespace rse::skin {
void reconstructFile(const std::filesystem::path &input,
                     const std::filesystem::path &output, bool anatomy) {
  std::ifstream file(input, std::ios::binary);
  std::array<unsigned, 4> h{};
  static_assert(sizeof(Tri) == 12 && sizeof(Vec) == 12);
  check(bool(file.read(reinterpret_cast<char *>(h.data()), sizeof(h))));
  const auto [magic, n, f, t] = h;
  check(magic == 0x31475352 && n && n <= 100000 && f && f <= 60000 && t &&
        t <= 8192);
  check((uint64_t(n) + f) * t <= 3000000 && !std::filesystem::exists(output));
  Sequence data;
  data.faces.resize(f);
  check(
      bool(file.read(reinterpret_cast<char *>(data.faces.data()), 12ull * f)));
  for (unsigned i = 0; i < t; ++i) {
    auto &pose = data.poses.emplace_back(n);
    check(bool(file.read(reinterpret_cast<char *>(pose.data()), 12ull * n)));
  }
  check(file.peek() == std::char_traits<char>::eof());
  auto result = reconstruct(std::move(data), anatomy);
  h[1] = unsigned(result.poses.front().size());
  h[2] = unsigned(result.faces.size());
  std::ofstream out(output, std::ios::binary);
  out.write(reinterpret_cast<const char *>(h.data()), sizeof(h));
  out.write(reinterpret_cast<const char *>(result.faces.data()), 12ull * h[2]);
  for (auto &pose : result.poses)
    out.write(reinterpret_cast<const char *>(pose.data()), 12ull * h[1]);
  check(out.flush().good());
}
} // namespace rse::skin
