// 운영체제와 상관없이 같은 결과를 내는 난수 함수를 확인함.
// 기대값은 macOS에서 구한 값이며, GitHub Actions에서 Linux와 Windows도 같은지 확인함.

#include <algorithm>
#include <cmath>
#include <random>
#include <vector>

#include "ai/random.h"
#include "test_runner.h"

TEST(Random, Mt19937IsFixedByStandard) {
  // C++ 표준이 정한 값: 기본 시드의 10000번째 수는 4123659995
  std::mt19937 random;
  random.discard(9999);
  EXPECT_EQ(static_cast<unsigned long>(random()), 4123659995ul);
}

TEST(Random, UniformStaysInsideOpenInterval) {
  std::mt19937 random(1);
  double sum = 0.0;
  bool inside = true;
  for (int i = 0; i < 10000; ++i) {
    const double u = terdoc::UniformOpen(random);
    inside = inside && u > 0.0 && u < 1.0;
    sum += u;
  }
  EXPECT_TRUE(inside);
  EXPECT_NEAR(sum / 10000, 0.5, 0.01);
}

TEST(Random, NormalHasMeanZeroAndVarianceOne) {
  std::mt19937 random(2);
  double sum = 0.0;
  double squares = 0.0;
  const int n = 20000;
  for (int i = 0; i < n; ++i) {
    const double z = terdoc::StandardNormal(random);
    sum += z;
    squares += z * z;
  }
  EXPECT_NEAR(sum / n, 0.0, 0.03);
  EXPECT_NEAR(squares / n - (sum / n) * (sum / n), 1.0, 0.05);
}

TEST(Random, SameSeedGivesSameValuesOnEveryPlatform) {
  std::mt19937 random(42);
  EXPECT_NEAR(terdoc::StandardNormal(random), 0.404026086705749, 1e-12);
  std::mt19937 again(42);
  std::vector<std::size_t> items = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9};
  terdoc::Shuffle(items, again);
  EXPECT_EQ(items,
            std::vector<std::size_t>({1, 3, 9, 7, 6, 0, 8, 4, 5, 2}));
  std::sort(items.begin(), items.end());  // 섞어도 빠지거나 겹치는 수가 없음
  EXPECT_EQ(items,
            std::vector<std::size_t>({0, 1, 2, 3, 4, 5, 6, 7, 8, 9}));
}
