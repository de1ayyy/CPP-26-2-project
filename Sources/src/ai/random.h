// 운영체제와 상관없이 같은 결과를 내는 난수 함수.
//
// std::mt19937이 내는 정수는 C++ 표준이 정해 두어 어디서나 같지만,
// std::normal_distribution과 std::shuffle은 표준 라이브러리마다 계산 방법이 달라
// 같은 시드로도 macOS(libc++)와 Linux·Windows(libstdc++)의 결과가 달랐음
// (12/5 GitHub Actions에서 분류 정확도가 0.867과 0.883으로 갈림).
// 그래서 mt19937의 정수만 쓰고 나머지 계산은 직접 구현함.

#ifndef TERDOC_AI_RANDOM_H_
#define TERDOC_AI_RANDOM_H_

#include <cstddef>
#include <random>
#include <vector>

namespace terdoc {

// (0, 1) 구간의 실수. 0과 1은 나오지 않음
double UniformOpen(std::mt19937& random);

// 평균 0, 표준편차 1인 정규분포 (Box-Muller 변환)
double StandardNormal(std::mt19937& random);

// 피셔-예이츠 섞기: 뒤에서부터 앞쪽의 아무 칸과 바꿈
void Shuffle(std::vector<std::size_t>& items, std::mt19937& random);

}  // namespace terdoc

#endif  // TERDOC_AI_RANDOM_H_
