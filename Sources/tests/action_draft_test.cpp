// 근거 검증 조치 초안(문장 나누기, 질의, MMR, 근거 검증, 고르기)을 확인함.

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <system_error>
#include <vector>

#include "ai/action_draft.h"
#include "ai/report_assistant.h"
#include "file/document_file.h"
#include "file/version_store.h"
#include "test_runner.h"
#include "text/utf8.h"

using terdoc::ActionDraft;
using terdoc::DraftSentence;
using terdoc::Evidence;
using terdoc::EvidenceState;

namespace {

std::u32string U32(const std::string& text) {
  const std::vector<terdoc::CodePoint> chars = terdoc::DecodeUtf8(text);
  return std::u32string(chars.begin(), chars.end());
}

// 지난 보고서 폴더. 만들 때 비우고, 사라질 때 지움 (.versions 폴더도 함께)
class DraftFolder {
 public:
  DraftFolder()
      : path_(std::filesystem::temp_directory_path() / "terdoc_draft_test") {
    std::error_code ignored;
    std::filesystem::remove_all(path_, ignored);
    std::filesystem::create_directories(path_);
  }
  ~DraftFolder() {
    std::error_code ignored;
    std::filesystem::remove_all(path_, ignored);
  }
  std::string path() const { return path_.u8string(); }
  std::string File(const std::string& name) const {
    return (path_ / std::filesystem::u8path(name)).u8string();
  }
  void Write(const std::string& name, const std::string& text) const {
    std::string error;
    terdoc::SaveDocument(File(name), U32(text), error);
  }
  // 지금 파일 내용을 버전으로 남김
  void SaveVersion(const std::string& name) const {
    std::u32string text;
    terdoc::LoadDocument(File(name), text);
    terdoc::VersionInfo saved;
    std::string error;
    terdoc::VersionStore(File(name)).Save(text, "2026-12-18 09:00", saved,
                                          error);
  }
  // 버전 목록 파일의 글 한 곳을 바꿈
  void EditIndex(const std::string& name, const std::string& from,
                 const std::string& to) const {
    const std::string index = terdoc::VersionStore(File(name)).IndexPath();
    std::string bytes;
    {
      std::ifstream in(std::filesystem::u8path(index), std::ios::binary);
      bytes.assign(std::istreambuf_iterator<char>(in),
                   std::istreambuf_iterator<char>());
    }
    const std::size_t at = bytes.find(from);
    if (at != std::string::npos) bytes.replace(at, from.size(), to);
    std::ofstream(std::filesystem::u8path(index), std::ios::binary) << bytes;
  }

 private:
  std::filesystem::path path_;
};

}  // namespace

TEST(ActionDraft, SplitsSentencesWithoutBreakingNumbers) {
  const std::vector<std::string> sentences = terdoc::SplitSentences(
      "502 비율이 0.1% 아래로 내려감. 설정을 되돌림!\n다시 배포함? 확인함");
  EXPECT_EQ(sentences.size(), std::size_t{4});
  if (sentences.size() != 4) return;
  EXPECT_EQ(sentences[0], std::string("502 비율이 0.1% 아래로 내려감."));
  EXPECT_EQ(sentences[1], std::string("설정을 되돌림!"));
  EXPECT_EQ(sentences[2], std::string("다시 배포함?"));
  EXPECT_EQ(sentences[3], std::string("확인함"));
  EXPECT_TRUE(terdoc::SplitSentences("  \n ").empty());
}

TEST(ActionDraft, ReadsSectionsInBothLayouts) {
  // 지난 보고서처럼 제목과 글이 붙은 경우와 Ctrl+T 양식처럼 빈 줄로 떨어진 경우
  const std::string joined = "증상\n디스크가 참\n\n조치\n로그를 지움";
  const std::string form =
      "증상\n\n/var 100%\n\n\n원인\n\n\n조치\n\n\n재발 방지\n";
  EXPECT_EQ(terdoc::SectionText(joined, "증상"), std::string("디스크가 참"));
  EXPECT_EQ(terdoc::SectionText(joined, "조치"), std::string("로그를 지움"));
  EXPECT_EQ(terdoc::SectionText(form, "증상"), std::string("/var 100%"));
  EXPECT_EQ(terdoc::SectionText(form, "원인"), std::string(""));
  EXPECT_EQ(terdoc::SectionText("제목만 있음", "증상"), std::string(""));
  EXPECT_TRUE(terdoc::IsSectionHeading(" 재발 방지 "));
  EXPECT_FALSE(terdoc::IsSectionHeading("조치함"));
}

TEST(ActionDraft, QueryUsesSymptomSummaryAndType) {
  const std::string document =
      "제목: 웹 장애\n\n증상\n/var가 가득 참\n"
      "[로그 요약] 2026-12-18 02:14 | app.log 1-20줄 | 묶음 2개 | 해시 1a2b\n"
      "| 새로 나옴 | 10건 | 11줄부터 | write() failed (<*> No space\n"
      "| 많음 | 10건 | 1줄부터 | GET /api <*>\n"
      "[기록 끝]\n\n원인\n모름\n";
  // 증상 칸이 있으면 커서 문단 대신 증상 칸을 씀. 기록 줄은 낱말만 꺼내고
  // "많음" 묶음과 <*>는 뺌
  EXPECT_EQ(terdoc::DraftQuery(document, "모름", "디스크"),
            std::string("/var가 가득 참 write() failed No space 디스크"));
  // 증상 칸이 없으면 커서 문단을 씀
  EXPECT_EQ(terdoc::DraftQuery("메모리가 부족함", "메모리가 부족함", ""),
            std::string("메모리가 부족함"));
}

TEST(ActionDraft, MmrSkipsNearDuplicateSentence) {
  // 0과 1은 거의 같은 문장, 2는 조금 덜 관련 있지만 다른 문장
  const std::vector<double> relevance = {1.0, 0.95, 0.7};
  const std::vector<std::vector<double>> similarity = {
      {1.0, 0.9, 0.1}, {0.9, 1.0, 0.1}, {0.1, 0.1, 1.0}};
  // 1번: 0.7×0.95 − 0.3×0.9 = 0.395, 2번: 0.7×0.7 − 0.3×0.1 = 0.46
  const std::vector<std::size_t> mmr =
      terdoc::SelectMmr(relevance, similarity, 2);
  EXPECT_EQ(mmr.size(), std::size_t{2});
  if (mmr.size() != 2) return;
  EXPECT_EQ(mmr[0], std::size_t{0});
  EXPECT_EQ(mmr[1], std::size_t{2});
  const std::vector<std::size_t> by_score =
      terdoc::SelectByScore(relevance, 2);
  EXPECT_EQ(by_score[1], std::size_t{1});
  // λ = 1이면 점수 순과 같음
  EXPECT_EQ(terdoc::SelectMmr(relevance, similarity, 2, 1.0)[1],
            std::size_t{1});
  EXPECT_EQ(terdoc::SelectMmr(relevance, similarity, 5).size(),
            std::size_t{3});
  EXPECT_NEAR(terdoc::TokenCosine({"가", "나"}, {"가", "다"}), 0.5, 1e-9);
  EXPECT_NEAR(terdoc::TokenCosine({}, {"가"}), 0.0, 1e-9);
}

TEST(ActionDraft, ChecksEvidenceWithVersions) {
  DraftFolder folder;
  folder.Write("a.tdoc", "조치\n로그를 지움");
  Evidence evidence = terdoc::CheckEvidence(folder.File("a.tdoc"));
  EXPECT_TRUE(evidence.state == EvidenceState::kNoVersions);

  folder.SaveVersion("a.tdoc");
  evidence = terdoc::CheckEvidence(folder.File("a.tdoc"));
  EXPECT_TRUE(evidence.state == EvidenceState::kVerified);
  EXPECT_EQ(evidence.version, 1);

  folder.Write("a.tdoc", "조치\n서버를 바로 재부팅함");  // 저장 뒤 고침
  EXPECT_TRUE(terdoc::CheckEvidence(folder.File("a.tdoc")).state ==
              EvidenceState::kChanged);

  folder.SaveVersion("a.tdoc");  // 2번 버전으로 남기면 다시 검증됨
  EXPECT_EQ(terdoc::CheckEvidence(folder.File("a.tdoc")).version, 2);
  folder.EditIndex("a.tdoc", "09:00", "09:01");  // 목록 줄을 고침
  EXPECT_TRUE(terdoc::CheckEvidence(folder.File("a.tdoc")).state ==
              EvidenceState::kBroken);
  // 목록 첫 줄을 고쳐 목록을 읽을 수 없어도 체인이 끊긴 것으로 봄
  folder.EditIndex("a.tdoc", "TERDOC", "XERDOC");
  EXPECT_TRUE(terdoc::CheckEvidence(folder.File("a.tdoc")).state ==
              EvidenceState::kBroken);
  EXPECT_EQ(terdoc::EvidenceName(EvidenceState::kChanged),
            std::string("저장 뒤 바뀜"));
}

TEST(ActionDraft, DraftCitesSourcesAndDropsChangedEvidence) {
  DraftFolder folder;
  folder.Write("disk1.tdoc",
               "증상\n디스크가 가득 참\n\n조치\n로그를 압축해 옮김. "
               "logrotate 설정을 되돌림.");
  folder.Write("disk2.tdoc",
               "증상\n디스크 공간이 없음\n\n조치\n로그를 압축해 옮김. "
               "경보 기준을 80%로 낮춤.");
  folder.Write("disk3.tdoc", "증상\n디스크가 꽉 참\n\n조치\n서버를 재부팅함.");
  folder.Write("cert.tdoc", "증상\n인증서 만료\n\n조치\n인증서를 다시 발급함.");
  folder.SaveVersion("disk1.tdoc");
  folder.SaveVersion("disk3.tdoc");
  folder.Write("disk3.tdoc", "증상\n디스크가 꽉 참\n\n조치\n디스크를 지움.");

  terdoc::ReportAssistant assistant(folder.path(), "");
  std::string error;
  const ActionDraft draft = assistant.DraftActions(
      "디스크 가득 공간", "로그를 압축해 옮김. 이미 넣음", true, error);
  EXPECT_EQ(error, std::string(""));
  EXPECT_EQ(draft.dropped, std::size_t{1});  // 저장 뒤 바뀐 disk3
  // 문서에 이미 있는 문장은 고르지 않음
  EXPECT_EQ(draft.sentences.size(), std::size_t{2});
  for (const DraftSentence& sentence : draft.sentences) {
    EXPECT_TRUE(sentence.source == "disk1.tdoc" ||
                sentence.source == "disk2.tdoc");
    EXPECT_TRUE(sentence.text != "로그를 압축해 옮김.");
    EXPECT_EQ(sentence.paragraph, 2);
  }
  DraftSentence verified{"logrotate 설정을 되돌림.", "disk1.tdoc", 2, 1.0,
                         {EvidenceState::kVerified, 1}};
  EXPECT_EQ(terdoc::DraftLine(verified),
            std::string("logrotate 설정을 되돌림. (출처: disk1.tdoc 2번 "
                        "문단, 1번 버전, 검증됨)"));
  DraftSentence unversioned{"경보 기준을 80%로 낮춤.", "disk2.tdoc", 2, 0.8,
                            {}};
  EXPECT_EQ(terdoc::DraftCitation(unversioned),
            std::string("(출처: disk2.tdoc 2번 문단, 버전 없음)"));
}

TEST(ActionDraft, FindsActionParagraphAfterFormHeading) {
  DraftFolder folder;
  folder.Write("form.tdoc",
               "증상\n\n디스크가 가득 참\n\n조치\n\n로그를 지움.\n\n"
               "재발 방지\n\n경보를 둠.");
  terdoc::ReportAssistant assistant(folder.path(), "");
  std::string error;
  const ActionDraft draft =
      assistant.DraftActions("디스크 가득", "", false, error);
  EXPECT_EQ(draft.sentences.size(), std::size_t{1});
  if (draft.sentences.empty()) return;
  EXPECT_EQ(draft.sentences[0].text, std::string("로그를 지움."));
  EXPECT_EQ(draft.sentences[0].paragraph, 4);
}
