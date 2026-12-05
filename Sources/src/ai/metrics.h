// 검색과 분류 결과를 수치로 평가하는 함수.

#ifndef TERDOC_AI_METRICS_H_
#define TERDOC_AI_METRICS_H_

#include <cstddef>
#include <string>
#include <vector>

namespace terdoc {

// 검색 평가 (ranked는 점수 순 파일 이름, relevant는 정답 파일 이름)
// 위에서 k개 중 정답 비율
double PrecisionAtK(const std::vector<std::string>& ranked,
                    const std::vector<std::string>& relevant, std::size_t k);
// 정답 중 위에서 k개 안에 든 비율
double RecallAtK(const std::vector<std::string>& ranked,
                 const std::vector<std::string>& relevant, std::size_t k);
// 첫 정답 순위의 역수 (1위면 1, 2위면 0.5, 없으면 0). 질의 평균이 MRR
double ReciprocalRank(const std::vector<std::string>& ranked,
                      const std::vector<std::string>& relevant);

// 분류 평가
struct ClassificationReport {
  double accuracy = 0.0;
  double macro_f1 = 0.0;          // 유형별 F1의 평균 (유형마다 같은 무게)
  std::vector<double> f1;         // 유형별 F1
  // confusion[정답][예측] = 개수
  std::vector<std::vector<int>> confusion;
};

ClassificationReport EvaluateClassification(const std::vector<int>& truth,
                                            const std::vector<int>& predicted,
                                            int classes);

}  // namespace terdoc

#endif  // TERDOC_AI_METRICS_H_
