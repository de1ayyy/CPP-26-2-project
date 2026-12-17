// 명령줄 AI 도우미(검색, 검색 평가, 학습, 분류, 로그 묶음 평가)의 출력을
// 확인함.

#include <filesystem>
#include <fstream>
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
  EXPECT_TRUE(Contains(text, "BM25, 파일 24개, 문단 120개"));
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
  EXPECT_TRUE(Contains(text, "질의 40개"));
  EXPECT_TRUE(Contains(text, "공백 단어 + TF 코사인"));
  EXPECT_TRUE(Contains(text, "음절 2-gram + BM25"));
}

TEST(AiCommands, DraftPicksActionSentencesWithSources) {
  const std::string document =
      (std::filesystem::temp_directory_path() / "terdoc_cmd_draft.txt")
          .u8string();
  std::ofstream(std::filesystem::u8path(document), std::ios::binary)
      << "증상\n/var 사용률이 100%라 nginx가 로그를 쓰지 못함\n\n조치\n";
  std::ostringstream out;
  std::ostringstream err;
  EXPECT_EQ(terdoc::RunDraftCommand({"data/reports", document}, out, err), 0);
  const std::string text = out.str();
  EXPECT_TRUE(Contains(text, "조치 초안 (질의: /var 사용률이 100%라"));
  EXPECT_TRUE(Contains(text, "1. 7일이 지난 로그를 압축해 백업 서버로 옮기고 "
                             "지움. (출처: r01_disk_log_full.tdoc 4번 문단, "
                             "버전 없음)"));
  EXPECT_TRUE(err.str().empty());

  std::ofstream(std::filesystem::u8path(document), std::ios::binary) << " ";
  EXPECT_EQ(terdoc::RunDraftCommand({"data/reports", document}, out, err), 1);
  EXPECT_TRUE(Contains(err.str(), "질의로 쓸 증상이 없음"));
  EXPECT_EQ(terdoc::RunDraftCommand({"data/reports"}, out, err), 1);
  std::filesystem::remove(std::filesystem::u8path(document));
}

TEST(AiCommands, DraftEvalComparesMmrAndCatchesChangedEvidence) {
  std::ostringstream out;
  std::ostringstream err;
  EXPECT_EQ(terdoc::RunDraftEvalCommand({"data/reports", "data/queries.tsv"},
                                        out, err),
            0);
  const std::string text = out.str();
  EXPECT_TRUE(Contains(text, "질의 40개, 문장 3개씩"));
  EXPECT_TRUE(Contains(text, "MMR (λ=0.7, 사용)"));
  // 저장 뒤 고친 보고서의 문장은 하나도 내지 않아야 함
  EXPECT_TRUE(Contains(text, "고친 근거에서 낸 문장 0개"));
  EXPECT_TRUE(Contains(text, "출처 있음 120개"));
  EXPECT_FALSE(std::filesystem::exists(std::filesystem::temp_directory_path() /
                                       "terdoc_draft_eval"));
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

TEST(AiCommands, LogEvalComparesDrainWithBaseline) {
  const std::string path =
      (std::filesystem::temp_directory_path() / "Test_2k.log_structured.csv")
          .u8string();
  {
    std::ofstream out(std::filesystem::u8path(path), std::ios::binary);
    out << "LineId,Content,EventId\n"
        << "1,session opened for user root,E1\n"
        << "2,session opened for user deploy,E1\n"
        << "3,\"open file 7, mode r\",E2\n"
        << "4,\"open file 9, mode r\",E2\n";
  }
  std::ostringstream out;
  std::ostringstream err;
  EXPECT_EQ(terdoc::RunLogEvalCommand({path}, out, err), 0);
  // 단순 묶기는 사용자 이름을 못 묶어 0.5, Drain은 1.0
  EXPECT_TRUE(out.str().find("Test          4      2          0.500      "
                             "1.000") != std::string::npos);
  EXPECT_TRUE(out.str().find("전체 4줄 요약") != std::string::npos);
  EXPECT_EQ(terdoc::RunLogEvalCommand({}, out, err), 1);
  EXPECT_EQ(terdoc::RunLogEvalCommand({path, "--st", "2"}, out, err), 1);
  EXPECT_EQ(terdoc::RunLogSummaryCommand({path + ".없음"}, out, err), 1);
  std::filesystem::remove(std::filesystem::u8path(path));
}
