// 명령줄 AI 도우미(--search, --search-eval, --train, --classify)의 출력을 확인함.

#include <filesystem>
#include <sstream>
#include <string>
#include <vector>

#include "ai/ai_commands.h"
#include "test_runner.h"

namespace {

bool Contains(const std::string& text, const std::string& part) {
  return text.find(part) != std::string::npos;
}

}  // namespace

TEST(AiCommands, SearchShowsMostSimilarReportFirst) {
  std::ostringstream out;
  std::ostringstream err;
  EXPECT_EQ(terdoc::RunSearchCommand(
                {"data/reports", "로그가 쌓여서 디스크 공간이 없어요"}, out,
                err),
            0);
  const std::string text = out.str();
  EXPECT_TRUE(Contains(text, "BM25, 파일 12개, 문단 60개"));
  EXPECT_TRUE(Contains(text, "1. r01_disk_log_full.tdoc"));
  EXPECT_TRUE(err.str().empty());
}

TEST(AiCommands, SearchAcceptsChoseongAndOtherRankers) {
  std::ostringstream out;
  std::ostringstream err;
  EXPECT_EQ(terdoc::RunSearchCommand({"data/reports", "ㅇㅈㅅ ㅁㄹ"}, out, err),
            0);
  EXPECT_TRUE(Contains(out.str(), "(초성,"));
  EXPECT_TRUE(Contains(out.str(), "1. r09_auth_cert_expired.tdoc"));
  out.str("");
  EXPECT_EQ(terdoc::RunSearchCommand({"data/reports", "DNS", "tfidf"}, out,
                                     err),
            0);
  EXPECT_TRUE(Contains(out.str(), "TF-IDF 코사인"));
  EXPECT_TRUE(Contains(out.str(), "1. r05_network_dns.tdoc"));
}

TEST(AiCommands, SearchReportsBadArguments) {
  std::ostringstream out;
  std::ostringstream err;
  EXPECT_EQ(terdoc::RunSearchCommand({"data/reports"}, out, err), 1);
  EXPECT_TRUE(Contains(err.str(), "사용법"));
  err.str("");
  EXPECT_EQ(terdoc::RunSearchCommand({"data/reports", "질의", "bm99"}, out, err),
            1);
  EXPECT_TRUE(Contains(err.str(), "bm25, tfidf, tf"));
  err.str("");
  EXPECT_EQ(terdoc::RunSearchCommand({"없는폴더", "질의"}, out, err), 1);
  EXPECT_TRUE(Contains(err.str(), "폴더를 열 수 없음"));
  std::ostringstream nothing;
  EXPECT_EQ(terdoc::RunSearchCommand({"data/reports", "양자역학"}, nothing,
                                     err),
            0);
  EXPECT_TRUE(Contains(nothing.str(), "비슷한 기록이 없음"));
}

TEST(AiCommands, SearchEvalComparesSixMethods) {
  std::ostringstream out;
  std::ostringstream err;
  EXPECT_EQ(terdoc::RunSearchEvalCommand({"data/reports", "data/queries.tsv"},
                                         out, err),
            0);
  const std::string text = out.str();
  EXPECT_TRUE(Contains(text, "질의 20개"));
  EXPECT_TRUE(Contains(text, "공백 단어 + TF 코사인"));
  EXPECT_TRUE(Contains(text, "음절 2-gram + BM25"));
}

TEST(AiCommands, TrainSavesModelThatClassifyLoads) {
  const std::string model =
      (std::filesystem::temp_directory_path() / "terdoc_cmd_model.bin")
          .u8string();
  std::ostringstream out;
  std::ostringstream err;
  EXPECT_EQ(terdoc::RunTrainCommand(
                {"data/train.tsv", "data/test.tsv", model}, out, err),
            0);
  EXPECT_TRUE(Contains(out.str(), "학습 데이터 180문장, 평가 데이터 60문장"));
  EXPECT_TRUE(Contains(out.str(), "나이브 베이즈"));
  EXPECT_TRUE(Contains(out.str(), "모델 저장"));

  std::ostringstream result;
  EXPECT_EQ(terdoc::RunClassifyCommand({model, "디스크가 꽉 차서 로그를 못 씀"},
                                       result, err),
            0);
  EXPECT_TRUE(Contains(result.str(), "→ 디스크"));
  std::filesystem::remove(std::filesystem::u8path(model));

  std::ostringstream missing;
  EXPECT_EQ(terdoc::RunClassifyCommand({model, "문장"}, out, missing), 1);
  EXPECT_TRUE(Contains(missing.str(), "모델 파일을 열 수 없음"));
}
