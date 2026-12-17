// 편집 중인 문서의 장애 유형을 상태 표시줄에 보여 주기 위한 분류.
// --train으로 저장한 DNN 모델을 읽어 유형별 확률을 구하고, 가장 높은 확률이
// 기준(0.5) 미만이면 유형을 정하지 않고 후보 2개를 보여 줌.
// 학습 데이터가 작아 확신이 낮은 결과를 하나로 단정하지 않기 위함임.

#ifndef TERDOC_AI_TYPE_GUESSER_H_
#define TERDOC_AI_TYPE_GUESSER_H_

#include <string>
#include <vector>

#include "ai/neural_net.h"
#include "ai/text_classifier.h"

namespace terdoc {

constexpr double kTypeThreshold = 0.5;

struct TypeGuess {
  bool decided = false;  // 가장 높은 확률이 기준 이상이면 true
  std::string first;     // 확률이 가장 높은 유형
  double first_probability = 0.0;
  std::string second;    // 두 번째 유형 (유형이 하나뿐이면 빈 문자열)
  double second_probability = 0.0;
};

// 유형별 확률(probabilities[i]는 labels[i]의 확률)로 유형을 정함.
// 확률이 같으면 labels 앞쪽 유형을 먼저 둠.
TypeGuess DecideType(const Vector& probabilities,
                     const std::vector<std::string>& labels,
                     double threshold = kTypeThreshold);

// 상태 표시줄에 넣을 글. 예: "유형 디스크 83%",
// 정하지 못하면 "유형 미정: 디스크 41%·메모리 33%"
std::string DescribeType(const TypeGuess& guess);

class TypeGuesser {
 public:
  // --train으로 저장한 모델 파일을 읽음
  bool Load(const std::string& path, std::string& error);
  bool loaded() const { return loaded_; }
  const std::vector<std::string>& labels() const { return labels_; }
  TypeGuess Guess(const std::string& text);
  TypeGuess Guess(const std::u32string& text);  // 편집기 버퍼의 글

 private:
  MlpClassifier model_;
  std::vector<std::string> labels_;
  bool loaded_ = false;
};

}  // namespace terdoc

#endif  // TERDOC_AI_TYPE_GUESSER_H_
