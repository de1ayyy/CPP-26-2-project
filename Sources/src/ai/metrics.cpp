#include "ai/metrics.h"

#include <algorithm>

namespace terdoc {
namespace {

bool Contains(const std::vector<std::string>& list, const std::string& item) {
  return std::find(list.begin(), list.end(), item) != list.end();
}

std::size_t HitsInTop(const std::vector<std::string>& ranked,
                      const std::vector<std::string>& relevant,
                      std::size_t k) {
  std::size_t hits = 0;
  for (std::size_t i = 0; i < ranked.size() && i < k; ++i) {
    if (Contains(relevant, ranked[i])) ++hits;
  }
  return hits;
}

}  // namespace

double PrecisionAtK(const std::vector<std::string>& ranked,
                    const std::vector<std::string>& relevant, std::size_t k) {
  if (k == 0) return 0.0;
  return static_cast<double>(HitsInTop(ranked, relevant, k)) / k;
}

double RecallAtK(const std::vector<std::string>& ranked,
                 const std::vector<std::string>& relevant, std::size_t k) {
  if (relevant.empty()) return 0.0;
  return static_cast<double>(HitsInTop(ranked, relevant, k)) /
         relevant.size();
}

double ReciprocalRank(const std::vector<std::string>& ranked,
                      const std::vector<std::string>& relevant) {
  for (std::size_t i = 0; i < ranked.size(); ++i) {
    if (Contains(relevant, ranked[i])) return 1.0 / (i + 1);
  }
  return 0.0;
}

ClassificationReport EvaluateClassification(const std::vector<int>& truth,
                                            const std::vector<int>& predicted,
                                            int classes) {
  ClassificationReport report;
  report.confusion.assign(classes, std::vector<int>(classes, 0));
  report.f1.assign(classes, 0.0);
  const std::size_t n = std::min(truth.size(), predicted.size());
  if (n == 0 || classes <= 0) return report;
  int correct = 0;
  for (std::size_t i = 0; i < n; ++i) {
    ++report.confusion[truth[i]][predicted[i]];
    if (truth[i] == predicted[i]) ++correct;
  }
  report.accuracy = static_cast<double>(correct) / n;
  double f1_sum = 0.0;
  for (int c = 0; c < classes; ++c) {
    int predicted_c = 0;  // c로 예측한 수 (열 합)
    int actual_c = 0;     // 정답이 c인 수 (행 합)
    for (int other = 0; other < classes; ++other) {
      predicted_c += report.confusion[other][c];
      actual_c += report.confusion[c][other];
    }
    const int true_positive = report.confusion[c][c];
    const double precision =
        predicted_c > 0 ? static_cast<double>(true_positive) / predicted_c
                        : 0.0;
    const double recall =
        actual_c > 0 ? static_cast<double>(true_positive) / actual_c : 0.0;
    report.f1[c] = precision + recall > 0.0
                       ? 2.0 * precision * recall / (precision + recall)
                       : 0.0;
    f1_sum += report.f1[c];
  }
  report.macro_f1 = f1_sum / classes;
  return report;
}

}  // namespace terdoc
