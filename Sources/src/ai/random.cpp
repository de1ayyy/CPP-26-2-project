#include "ai/random.h"

#include <cmath>
#include <utility>

namespace terdoc {

double UniformOpen(std::mt19937& random) {
  // mt19937은 0 ~ 2^32-1의 정수를 냄. 0.5를 더해 0과 1을 피함
  return (static_cast<double>(random()) + 0.5) / 4294967296.0;
}

double StandardNormal(std::mt19937& random) {
  const double kPi = 3.14159265358979323846;
  const double u1 = UniformOpen(random);
  const double u2 = UniformOpen(random);
  return std::sqrt(-2.0 * std::log(u1)) * std::cos(2.0 * kPi * u2);
}

void Shuffle(std::vector<std::size_t>& items, std::mt19937& random) {
  for (std::size_t i = items.size(); i > 1; --i) {
    // 2^32에 비해 i가 아주 작아 나머지 연산의 치우침은 무시할 만함
    const std::size_t j = random() % i;
    std::swap(items[i - 1], items[j]);
  }
}

}  // namespace terdoc
