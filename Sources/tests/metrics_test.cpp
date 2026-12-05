// 검색 평가(P@k, Recall@k, 역순위)와 분류 평가(정확도, F1, 혼동 행렬)를 확인함.

#include <string>
#include <vector>

#include "ai/metrics.h"
#include "test_runner.h"

using terdoc::ClassificationReport;
using terdoc::EvaluateClassification;
using terdoc::PrecisionAtK;
using terdoc::RecallAtK;
using terdoc::ReciprocalRank;

TEST(Metrics, ScoresRankedSearchResults) {
  const std::vector<std::string> ranked = {"b", "a", "c"};
  const std::vector<std::string> relevant = {"a"};
  EXPECT_NEAR(PrecisionAtK(ranked, relevant, 1), 0.0, 1e-12);
  EXPECT_NEAR(PrecisionAtK(ranked, relevant, 3), 1.0 / 3, 1e-12);
  EXPECT_NEAR(RecallAtK(ranked, relevant, 3), 1.0, 1e-12);
  EXPECT_NEAR(ReciprocalRank(ranked, relevant), 0.5, 1e-12);  // 2위
}

TEST(Metrics, MissingAnswerScoresZero) {
  const std::vector<std::string> ranked = {"b", "c"};
  EXPECT_NEAR(ReciprocalRank(ranked, {"a"}), 0.0, 1e-12);
  EXPECT_NEAR(RecallAtK(ranked, {"a", "b"}, 3), 0.5, 1e-12);
  EXPECT_NEAR(RecallAtK(ranked, {}, 3), 0.0, 1e-12);
}

TEST(Metrics, CountsConfusionMatrixAndF1) {
  // 정답 0,0,1,1,2 / 예측 0,1,1,1,0
  const ClassificationReport report =
      EvaluateClassification({0, 0, 1, 1, 2}, {0, 1, 1, 1, 0}, 3);
  EXPECT_NEAR(report.accuracy, 0.6, 1e-12);
  EXPECT_EQ(report.confusion[0], std::vector<int>({1, 1, 0}));
  EXPECT_EQ(report.confusion[1], std::vector<int>({0, 2, 0}));
  EXPECT_EQ(report.confusion[2], std::vector<int>({1, 0, 0}));
  EXPECT_NEAR(report.f1[0], 0.5, 1e-12);  // 정밀도 1/2, 재현율 1/2
  EXPECT_NEAR(report.f1[1], 0.8, 1e-12);  // 정밀도 2/3, 재현율 1
  EXPECT_NEAR(report.f1[2], 0.0, 1e-12);  // 한 번도 맞히지 못함
  EXPECT_NEAR(report.macro_f1, 1.3 / 3, 1e-12);
}
