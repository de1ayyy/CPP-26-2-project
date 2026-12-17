// 장애 문장을 유형(디스크, 메모리, 네트워크, DB, 인증, 배포)으로 분류함.
//
// 분류기 부모 클래스 TextClassifier 아래에
//   - MlpClassifier: 해싱 특징 + 직접 학습한 DNN (neural_net.h)
//   - NaiveBayesClassifier: 비교 기준인 다항 나이브 베이즈
// 를 두어, 같은 평가 함수로 두 분류기를 비교함 (가상 함수, 다형성).

#ifndef TERDOC_AI_TEXT_CLASSIFIER_H_
#define TERDOC_AI_TEXT_CLASSIFIER_H_

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

#include "ai/neural_net.h"

namespace terdoc {

// 학습·평가 예제 하나
struct Example {
  std::string text;
  int label = 0;  // labels 목록의 번호
};

// "유형<Tab>문장" 줄로 된 파일을 읽음. 빈 줄과 '#'으로 시작하는 줄은 건너뜀.
// labels가 비어 있으면 처음 나온 순서대로 유형 이름을 채우고, 이미 차 있으면
// 그 목록에 없는 유형이 나올 때 오류로 봄(학습 데이터와 평가 데이터의 유형을 맞춤).
bool LoadExamples(const std::string& path, std::vector<std::string>& labels,
                  std::vector<Example>& examples, std::string& error);

// 문장을 고정 길이 벡터로 바꿈 (해싱 트릭).
// 토큰마다 해시값 % buckets 칸에 횟수를 더하고, 벡터 길이를 1로 맞춤.
// 어휘 사전을 저장하지 않아도 되어 모델 파일이 작고, 처음 보는 낱말도 칸을 가짐.
class HashingVectorizer {
 public:
  explicit HashingVectorizer(int buckets = 2048) : buckets_(buckets) {}
  int buckets() const { return buckets_; }
  Vector Transform(const std::string& text) const;
  // 글자 배열인 글 (편집기 버퍼). 결과는 UTF-8로 바꿔 넣은 것과 같음
  Vector Transform(const std::u32string& text) const;
  // 토큰이 들어가는 칸 번호 (FNV-1a 해시)
  int Bucket(const std::string& token) const;

 private:
  // 토큰 수를 센 특징을 길이 1로 맞춤
  static void Normalize(Vector& features);

  int buckets_;
};

class TextClassifier {
 public:
  virtual ~TextClassifier() = default;
  virtual std::string Name() const = 0;
  // 예제로 학습함. classes는 유형 수
  virtual void Train(const std::vector<Example>& examples, int classes) = 0;
  // 유형별 확률
  virtual Vector Probabilities(const std::string& text) = 0;
  // 확률이 가장 큰 유형 번호
  int Predict(const std::string& text);
};

struct MlpOptions {
  int buckets = 2048;  // 입력 크기
  int hidden = 32;     // 은닉층 뉴런 수
  int epochs = 40;
  int batch_size = 16;
  double learning_rate = 0.005;
  double weight_decay = 0.0;  // AdamOptions::weight_decay
  std::uint32_t seed = 42;    // 초기화와 섞기에 쓰는 난수 시드
};

// 입력(해싱 특징) → Dense → ReLU → Dense → Softmax
class MlpClassifier : public TextClassifier {
 public:
  explicit MlpClassifier(MlpOptions options = MlpOptions());
  std::string Name() const override { return "DNN(MLP)"; }
  void Train(const std::vector<Example>& examples, int classes) override;
  Vector Probabilities(const std::string& text) override;
  // 글자 배열인 글 (편집기의 상태 표시줄 유형). 위와 결과가 같음
  Vector Probabilities(const std::u32string& text);

  const MlpOptions& options() const { return options_; }
  // 에폭마다 학습 데이터의 평균 손실
  const std::vector<double>& loss_history() const { return loss_history_; }

  // 유형 이름과 가중치를 파일로 저장하고 읽음
  bool Save(const std::string& path, const std::vector<std::string>& labels,
            std::string& error) const;
  bool Load(const std::string& path, std::vector<std::string>& labels,
            std::string& error);

 private:
  MlpOptions options_;
  HashingVectorizer vectorizer_;
  NeuralNet net_;
  std::vector<double> loss_history_;
};

// 다항 나이브 베이즈: P(유형) × Π P(토큰 | 유형)이 가장 큰 유형을 고름.
// 처음 보는 토큰도 확률이 0이 되지 않도록 alpha만큼 더함(라플라스 스무딩).
class NaiveBayesClassifier : public TextClassifier {
 public:
  explicit NaiveBayesClassifier(double alpha = 1.0) : alpha_(alpha) {}
  std::string Name() const override { return "나이브 베이즈"; }
  void Train(const std::vector<Example>& examples, int classes) override;
  Vector Probabilities(const std::string& text) override;

 private:
  double alpha_;
  std::vector<double> log_prior_;
  std::vector<std::unordered_map<std::string, int>> counts_;
  std::vector<long long> totals_;
  std::size_t vocabulary_size_ = 0;
};

}  // namespace terdoc

#endif  // TERDOC_AI_TEXT_CLASSIFIER_H_
