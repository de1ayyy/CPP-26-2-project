// 상태 표시줄의 장애 유형(기준 0.5 미만이면 후보 2개)을 확인함.

#include <filesystem>
#include <string>
#include <vector>

#include "ai/text_classifier.h"
#include "ai/type_guesser.h"
#include "test_runner.h"

using terdoc::DecideType;
using terdoc::DescribeType;
using terdoc::TypeGuess;

namespace {

const std::vector<std::string> kLabels = {"디스크", "메모리", "네트워크"};

}  // namespace

TEST(TypeGuesser, DecidesTypeWhenTopProbabilityIsHalfOrMore) {
  const TypeGuess guess = DecideType({0.83, 0.10, 0.07}, kLabels);
  EXPECT_TRUE(guess.decided);
  EXPECT_EQ(guess.first, std::string("디스크"));
  EXPECT_EQ(guess.second, std::string("메모리"));
  EXPECT_EQ(DescribeType(guess), std::string("유형 디스크 83%"));
  EXPECT_TRUE(DecideType({0.2, 0.5, 0.3}, kLabels).decided);  // 0.5는 정함
}

TEST(TypeGuesser, ShowsTwoCandidatesBelowHalf) {
  const TypeGuess guess = DecideType({0.26, 0.33, 0.41}, kLabels);
  EXPECT_FALSE(guess.decided);
  EXPECT_EQ(DescribeType(guess),
            std::string("유형 미정: 네트워크 41%·메모리 33%"));
  // 기준 바로 아래(0.49)도 정하지 않음
  EXPECT_FALSE(DecideType({0.49, 0.30, 0.21}, kLabels).decided);
  EXPECT_EQ(DescribeType(DecideType({0.49, 0.30, 0.21}, kLabels)),
            std::string("유형 미정: 디스크 49%·메모리 30%"));
  // 확률이 같으면 앞쪽 유형을 먼저 둠
  EXPECT_EQ(DescribeType(DecideType({0.4, 0.4, 0.2}, kLabels)),
            std::string("유형 미정: 디스크 40%·메모리 40%"));
}

TEST(TypeGuesser, IgnoresMismatchedProbabilities) {
  EXPECT_EQ(DescribeType(DecideType({0.9, 0.1}, kLabels)), std::string(""));
  EXPECT_EQ(DescribeType(DecideType({}, {})), std::string(""));
}

TEST(TypeGuesser, ShowsOneTypeWhenThereIsNoSecond) {
  // 유형이 하나뿐이면 기준 아래여도 후보 둘을 보일 수 없어 그 유형만 보임
  const TypeGuess guess = DecideType({0.4}, {"디스크"});
  EXPECT_FALSE(guess.decided);
  EXPECT_TRUE(guess.second.empty());
  EXPECT_EQ(DescribeType(guess), std::string("유형 디스크 40%"));
}

TEST(TypeGuesser, LoadsSavedModel) {
  terdoc::MlpOptions options;
  options.buckets = 128;
  options.epochs = 20;
  terdoc::MlpClassifier mlp(options);
  mlp.Train({{"디스크 용량 부족", 0}, {"메모리 누수", 1}, {"패킷 손실", 2}},
            3);
  const std::string path = (std::filesystem::temp_directory_path() /
                            "terdoc_type_model.bin")
                               .u8string();
  std::string error;
  EXPECT_TRUE(mlp.Save(path, kLabels, error));

  terdoc::TypeGuesser guesser;
  EXPECT_FALSE(guesser.loaded());
  EXPECT_TRUE(guesser.Load(path, error));
  EXPECT_EQ(guesser.labels(), kLabels);
  // 읽은 모델은 저장한 모델과 같은 확률을 냄
  const terdoc::Vector saved = mlp.Probabilities("디스크 용량");
  const TypeGuess guess = guesser.Guess("디스크 용량");
  const TypeGuess expected = DecideType(saved, kLabels);
  EXPECT_EQ(guess.first, expected.first);
  EXPECT_NEAR(guess.first_probability, expected.first_probability, 1e-12);
  EXPECT_EQ(guess.decided, expected.decided);
  std::filesystem::remove(std::filesystem::u8path(path));

  terdoc::TypeGuesser missing;
  EXPECT_FALSE(missing.Load(path, error));
  EXPECT_TRUE(missing.Guess("디스크").first.empty());
}
