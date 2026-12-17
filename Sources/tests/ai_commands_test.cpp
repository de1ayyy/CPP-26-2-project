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
  EXPECT_TRUE(Contains(text, "TF-IDF 코사인, 파일 24개, 문단 120개"));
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
  EXPECT_EQ(terdoc::RunSearchCommand({"data/reports", "DNS", "bm25"}, out,
                                     err),
            0);
  EXPECT_TRUE(Contains(out.str(), "(BM25,"));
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
  EXPECT_TRUE(Contains(err.str(), "tfidf, bm25, tf"));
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
  // 파일 점수 2가지와 5겹 교차 검증
  EXPECT_TRUE(Contains(text, "음절 2-gram + BM25            최고 문단   0.875"));
  EXPECT_TRUE(Contains(text, "음절 2-gram + TF-IDF 코사인   문단 합     0.950"));
  EXPECT_TRUE(Contains(text, "교차 검증 P@1 0.950"));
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

TEST(AiCommands, TrainEvalChoosesSettingsWithoutTestData) {
  std::ostringstream out;
  std::ostringstream err;
  EXPECT_EQ(terdoc::RunTrainEvalCommand({"data/train.tsv", "data/test.tsv"},
                                        out, err),
            0);
  const std::string text = out.str();
  EXPECT_TRUE(Contains(text, "검증용 분리: 학습 156문장으로 학습, 검증 36문장"));
  // 기본값보다 나은 설정이 없어 기본값을 그대로 씀 (12/17 측정)
  EXPECT_TRUE(Contains(text, "고른 설정 (기본값보다 높을 때만 바꿈): 에폭 40"));
  EXPECT_TRUE(Contains(text, "DNN 기본값                     0.883"));
  EXPECT_TRUE(Contains(text, "나이브 베이즈                  0.900"));
  EXPECT_TRUE(Contains(text, "5겹 교차 검증 (252문장"));
  EXPECT_TRUE(Contains(text, "평균  0.778 ± 0.059"));
  EXPECT_TRUE(err.str().empty());

  std::ostringstream usage;
  EXPECT_EQ(terdoc::RunTrainEvalCommand({"data/train.tsv"}, out, usage), 1);
  EXPECT_TRUE(Contains(usage.str(), "사용법"));
  std::ostringstream missing;
  EXPECT_EQ(terdoc::RunTrainEvalCommand({"없는.tsv", "data/test.tsv"}, out,
                                        missing),
            1);
  EXPECT_FALSE(missing.str().empty());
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
  EXPECT_TRUE(Contains(out.str(), "학습 데이터 192문장, 평가 데이터 60문장"));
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

TEST(AiCommands, CommandsRejectBadArgumentsAndFiles) {
  namespace fs = std::filesystem;
  const fs::path dir = fs::temp_directory_path() / "terdoc_ai_bad_args";
  fs::remove_all(dir);
  fs::create_directories(dir / "empty");
  const auto write = [&](const std::string& name, const std::string& text) {
    std::ofstream out(dir / name, std::ios::binary);
    out << text;
    return (dir / name).u8string();
  };
  const std::string empty = (dir / "empty").u8string();
  const std::string no_queries = write("q.tsv", "# 질의 없음\n질의만 있음\n");
  const std::string one_type = write("one.tsv", "디스크\t꽉 참\n디스크\t찼음\n");
  const std::string no_column = write("a.csv", "LineId,Text\n1,x\n");
  const std::string header_only = write("b.csv", "LineId,Content,EventId\n");
  const std::string one_query = write("q1.tsv", "디스크 가득\tr01.tdoc\n");
  std::ostringstream out;
  std::ostringstream err;

  // 인자 개수가 틀리면 모두 사용법을 알려 주고 1을 돌려줌
  EXPECT_EQ(terdoc::RunSearchEvalCommand({}, out, err), 1);
  EXPECT_EQ(terdoc::RunTrainCommand({}, out, err), 1);
  EXPECT_EQ(terdoc::RunClassifyCommand({}, out, err), 1);
  EXPECT_EQ(terdoc::RunLogSummaryCommand({}, out, err), 1);
  EXPECT_EQ(terdoc::RunDraftEvalCommand({}, out, err), 1);
  EXPECT_TRUE(Contains(err.str(), "사용법: terdoc --search-eval"));
  EXPECT_TRUE(Contains(err.str(), "사용법: terdoc --train"));
  EXPECT_TRUE(Contains(err.str(), "사용법: terdoc --classify"));
  EXPECT_TRUE(Contains(err.str(), "사용법: terdoc --logs"));
  EXPECT_TRUE(Contains(err.str(), "사용법: terdoc --draft-eval"));

  // 보고서가 없는 폴더, 없는 질의 파일, 질의가 없는 파일
  err.str("");
  EXPECT_EQ(terdoc::RunSearchEvalCommand({empty, no_queries}, out, err), 1);
  EXPECT_TRUE(Contains(err.str(), "보고서가 없음"));
  EXPECT_EQ(terdoc::RunSearchEvalCommand({"data/reports", empty + "/x.tsv"},
                                         out, err),
            1);
  EXPECT_TRUE(Contains(err.str(), "질의 파일을 열 수 없음"));
  EXPECT_EQ(
      terdoc::RunSearchEvalCommand({"data/reports", no_queries}, out, err), 1);
  EXPECT_TRUE(Contains(err.str(), "질의가 없음"));

  // 학습: 없는 파일, 유형이 하나뿐인 데이터
  EXPECT_EQ(terdoc::RunTrainCommand({empty + "/x.tsv", one_type,
                                     empty + "/m.bin"},
                                    out, err),
            1);
  EXPECT_EQ(terdoc::RunTrainCommand({one_type, one_type, empty + "/m.bin"},
                                    out, err),
            1);
  EXPECT_TRUE(Contains(err.str(), "유형이 2개 이상"));

  // 로그 묶음 평가: Content·EventId 칸이 없음, 줄이 없음
  EXPECT_EQ(terdoc::RunLogEvalCommand({no_column}, out, err), 1);
  EXPECT_TRUE(Contains(err.str(), "Content, EventId 칸이 없음"));
  EXPECT_EQ(terdoc::RunLogEvalCommand({header_only}, out, err), 1);
  EXPECT_TRUE(Contains(err.str(), "줄이 없음"));

  // 조치 초안: 없는 모델 파일, 근거 검증 평가에 보고서가 9개보다 적음
  EXPECT_EQ(terdoc::RunDraftCommand({"data/reports",
                                     "data/reports/r01_disk_log_full.tdoc",
                                     empty + "/m.bin"},
                                    out, err),
            1);
  EXPECT_EQ(terdoc::RunDraftEvalCommand({empty, one_query}, out, err), 1);
  EXPECT_TRUE(Contains(err.str(), "9개 이상"));
  fs::remove_all(dir);
}

TEST(AiCommands, LogSummaryAndDraftReadFiles) {
  namespace fs = std::filesystem;
  const fs::path log = fs::temp_directory_path() / "terdoc_ai_summary.log";
  {
    std::ofstream out(log, std::ios::binary);
    for (int i = 1; i <= 6; ++i) {
      out << "2026-12-17 10:0" << i << ":00 web-03 disk /var usage " << 90 + i
          << "%\n";
    }
  }
  std::ostringstream out;
  std::ostringstream err;
  // 로그 요약은 편집기의 Ctrl+W와 같은 기록을 출력함
  EXPECT_EQ(terdoc::RunLogSummaryCommand({log.u8string(), "2-5"}, out, err),
            0);
  EXPECT_TRUE(Contains(out.str(), "terdoc_ai_summary.log"));
  EXPECT_TRUE(Contains(out.str(), "2-5줄 | 묶음 1개"));
  EXPECT_TRUE(Contains(out.str(), "| 4건 | 2줄부터 | disk /var usage <*>"));
  fs::remove(log);

  // .tdoc 문서도 읽어 조치 초안을 만듦
  out.str("");
  EXPECT_EQ(terdoc::RunDraftCommand({"data/reports",
                                     "data/reports/r01_disk_log_full.tdoc"},
                                    out, err),
            0);
  EXPECT_TRUE(Contains(out.str(), "조치 초안 (질의:"));
}
