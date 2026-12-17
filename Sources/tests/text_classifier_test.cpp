// 장애 유형 분류(데이터 읽기, 해싱 특징, DNN, 나이브 베이즈, 모델 저장)를 확인함.

#include <cmath>
#include <filesystem>
#include <fstream>
#include <numeric>
#include <string>
#include <vector>

#include "ai/metrics.h"
#include "ai/text_classifier.h"
#include "test_runner.h"

using terdoc::Example;
using terdoc::HashingVectorizer;
using terdoc::MlpClassifier;
using terdoc::MlpOptions;
using terdoc::NaiveBayesClassifier;
using terdoc::Vector;

namespace {

std::filesystem::path TempFile(const std::string& name) {
  return std::filesystem::temp_directory_path() / name;
}

// 유형 3개(0 디스크, 1 메모리, 2 네트워크)의 작은 학습 데이터
std::vector<Example> ToyExamples() {
  return {{"디스크 용량 부족", 0},       {"디스크가 가득 참", 0},
          {"로그로 디스크 공간 없음", 0}, {"메모리 누수 발생", 1},
          {"메모리 부족으로 종료", 1},    {"힙 메모리 증가", 1},
          {"네트워크 연결 끊김", 2},      {"네트워크 지연 증가", 2},
          {"패킷 손실로 연결 실패", 2}};
}

double Sum(const Vector& values) {
  return std::accumulate(values.begin(), values.end(), 0.0);
}

}  // namespace

TEST(TextClassifier, LoadsTabSeparatedExamples) {
  const std::filesystem::path path = TempFile("terdoc_examples.tsv");
  std::ofstream(path) << "# 설명 줄\n디스크\t용량 부족\n\n메모리\t누수\r\n"
                         "디스크\t가득 참\n";
  std::vector<std::string> labels;
  std::vector<Example> examples;
  std::string error;
  EXPECT_TRUE(terdoc::LoadExamples(path.u8string(), labels, examples, error));
  EXPECT_EQ(labels, std::vector<std::string>({"디스크", "메모리"}));
  EXPECT_EQ(examples.size(), std::size_t{3});
  EXPECT_EQ(examples[1].text, std::string("누수"));  // \r은 버림
  EXPECT_EQ(examples[2].label, 0);

  // 평가 데이터에 학습 데이터에 없는 유형이 있으면 오류
  std::ofstream(path) << "보안\t해킹 시도\n";
  examples.clear();
  EXPECT_FALSE(terdoc::LoadExamples(path.u8string(), labels, examples, error));
  EXPECT_TRUE(error.find("보안") != std::string::npos);
  std::ofstream(path) << "탭 없는 줄\n";
  std::vector<std::string> fresh;
  EXPECT_FALSE(terdoc::LoadExamples(path.u8string(), fresh, examples, error));
  std::filesystem::remove(path);
}

TEST(TextClassifier, HashingFeaturesAreNormalizedAndStable) {
  const HashingVectorizer vectorizer(64);
  const Vector a = vectorizer.Transform("디스크 용량 부족");
  EXPECT_EQ(a.size(), std::size_t{64});
  double squares = 0.0;
  for (double x : a) squares += x * x;
  EXPECT_NEAR(squares, 1.0, 1e-12);  // 길이 1
  EXPECT_TRUE(a == vectorizer.Transform("디스크 용량 부족"));  // 늘 같음
  EXPECT_NEAR(Sum(vectorizer.Transform("")), 0.0, 1e-12);
  EXPECT_TRUE(vectorizer.Bucket("디스") >= 0 && vectorizer.Bucket("디스") < 64);
  // 편집기 버퍼처럼 글자 배열로 넣어도 같은 특징
  EXPECT_TRUE(a == vectorizer.Transform(std::u32string(U"디스크 용량 부족")));
  EXPECT_NEAR(Sum(vectorizer.Transform(std::u32string())), 0.0, 1e-12);
}

TEST(TextClassifier, NaiveBayesLearnsToyData) {
  NaiveBayesClassifier bayes;
  bayes.Train(ToyExamples(), 3);
  EXPECT_NEAR(Sum(bayes.Probabilities("디스크")), 1.0, 1e-9);
  EXPECT_EQ(bayes.Predict("디스크 공간 확보"), 0);
  EXPECT_EQ(bayes.Predict("메모리 사용량"), 1);
  EXPECT_EQ(bayes.Predict("연결 지연"), 2);
}

TEST(TextClassifier, MlpLearnsToyDataAndLossDrops) {
  MlpOptions options;
  options.buckets = 256;
  options.hidden = 16;
  options.epochs = 60;
  options.batch_size = 3;
  options.learning_rate = 0.01;
  MlpClassifier mlp(options);
  mlp.Train(ToyExamples(), 3);
  const std::vector<double>& losses = mlp.loss_history();
  EXPECT_EQ(losses.size(), std::size_t{60});
  EXPECT_TRUE(losses.back() < losses.front() / 10);
  EXPECT_NEAR(Sum(mlp.Probabilities("디스크")), 1.0, 1e-9);
  EXPECT_EQ(mlp.Predict("디스크 공간 확보"), 0);
  EXPECT_EQ(mlp.Predict("메모리 사용량"), 1);
  EXPECT_EQ(mlp.Predict("연결 지연"), 2);
}

TEST(TextClassifier, SameSeedGivesSameModel) {
  MlpOptions options;
  options.buckets = 128;
  options.epochs = 5;
  MlpClassifier first(options);
  MlpClassifier second(options);
  first.Train(ToyExamples(), 3);
  second.Train(ToyExamples(), 3);
  EXPECT_TRUE(first.Probabilities("메모리") == second.Probabilities("메모리"));
}

TEST(TextClassifier, SavesAndLoadsModelWithLabels) {
  MlpOptions options;
  options.buckets = 128;
  options.epochs = 20;
  MlpClassifier mlp(options);
  mlp.Train(ToyExamples(), 3);
  const std::string path = TempFile("terdoc_model.bin").u8string();
  const std::vector<std::string> labels = {"디스크", "메모리", "네트워크"};
  std::string error;
  EXPECT_TRUE(mlp.Save(path, labels, error));

  MlpClassifier loaded;  // 기본 설정(2048칸)이어도 파일의 칸 수를 따름
  std::vector<std::string> loaded_labels;
  EXPECT_TRUE(loaded.Load(path, loaded_labels, error));
  EXPECT_EQ(loaded_labels, labels);
  EXPECT_EQ(loaded.options().buckets, 128);
  EXPECT_TRUE(loaded.Probabilities("패킷 손실") ==
              mlp.Probabilities("패킷 손실"));

  std::ofstream(std::filesystem::u8path(path)) << "TERDOC 1\n문서";
  EXPECT_FALSE(loaded.Load(path, loaded_labels, error));
  EXPECT_TRUE(error.find("모델 파일이 아님") != std::string::npos);
  std::filesystem::remove(std::filesystem::u8path(path));
}

TEST(TextClassifier, ClassifiesHeldOutSampleData) {
  // data/의 학습 데이터 192문장으로 학습하고, 학습에 쓰지 않은 60문장으로 평가함
  std::vector<std::string> labels;
  std::vector<Example> train;
  std::vector<Example> test;
  std::string error;
  EXPECT_TRUE(terdoc::LoadExamples("data/train.tsv", labels, train, error));
  EXPECT_TRUE(terdoc::LoadExamples("data/test.tsv", labels, test, error));
  EXPECT_EQ(labels.size(), std::size_t{6});
  EXPECT_EQ(train.size(), std::size_t{192});
  EXPECT_EQ(test.size(), std::size_t{60});
  if (test.empty()) return;

  MlpClassifier mlp;
  NaiveBayesClassifier bayes;
  mlp.Train(train, 6);
  bayes.Train(train, 6);
  std::vector<int> truth;
  std::vector<int> mlp_predicted;
  std::vector<int> bayes_predicted;
  for (const Example& example : test) {
    truth.push_back(example.label);
    mlp_predicted.push_back(mlp.Predict(example.text));
    bayes_predicted.push_back(bayes.Predict(example.text));
  }
  const double mlp_accuracy =
      terdoc::EvaluateClassification(truth, mlp_predicted, 6).accuracy;
  const double bayes_accuracy =
      terdoc::EvaluateClassification(truth, bayes_predicted, 6).accuracy;
  // 6개 중 하나를 고르는 데 찍으면 약 0.17. 둘 다 0.8 이상이어야 함
  EXPECT_TRUE(mlp_accuracy >= 0.8);
  EXPECT_TRUE(bayes_accuracy >= 0.8);
  // 12/5 측정값 52/60, 12/17 지연 표현 문장 12개를 더한 뒤 53/60 (시드 42)
  EXPECT_NEAR(mlp_accuracy, 53.0 / 60, 1e-9);
  EXPECT_NEAR(bayes_accuracy, 54.0 / 60, 1e-9);
}
