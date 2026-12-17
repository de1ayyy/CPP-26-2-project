// 비슷한 장애 찾기(문단 나누기, 역색인, TF·TF-IDF 코사인, BM25, 초성)를 확인함.

#include <cmath>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "ai/search_index.h"
#include "file/document_file.h"
#include "test_runner.h"

using terdoc::Bm25Ranker;
using terdoc::Passage;
using terdoc::SearchHit;
using terdoc::SearchIndex;
using terdoc::TfCosineRanker;
using terdoc::TfIdfCosineRanker;

namespace {

SearchIndex MakeIndex(const std::vector<std::string>& texts) {
  SearchIndex index;
  for (std::size_t i = 0; i < texts.size(); ++i) {
    index.Add({"보고서" + std::to_string(i + 1) + ".tdoc", 1, texts[i]});
  }
  return index;
}

// 검색 결과의 문단 번호 목록
std::vector<std::size_t> Ids(const std::vector<SearchHit>& hits) {
  std::vector<std::size_t> ids;
  for (const SearchHit& hit : hits) ids.push_back(hit.id);
  return ids;
}

}  // namespace

TEST(SearchIndex, SplitsDocumentIntoParagraphs) {
  const std::vector<Passage> passages = terdoc::SplitPassages(
      "a.tdoc", "제목: 디스크 장애\n\n증상\n/var 사용률 100%\n\n  \n조치\r\n");
  EXPECT_EQ(passages.size(), std::size_t{3});
  EXPECT_EQ(passages[1].paragraph, 2);
  EXPECT_EQ(passages[1].text, std::string("증상\n/var 사용률 100%"));
  EXPECT_EQ(passages[2].text, std::string("조치"));  // \r과 빈 줄은 버림
  EXPECT_EQ(passages[2].source, std::string("a.tdoc"));
}

TEST(SearchIndex, BuildsInvertedIndex) {
  const SearchIndex index =
      MakeIndex({"디스크가 가득 참", "디스크를 비움", "메모리 부족"});
  EXPECT_EQ(index.size(), std::size_t{3});
  EXPECT_EQ(index.DocumentFrequency("디스"), std::size_t{2});
  EXPECT_EQ(index.DocumentFrequency("메모"), std::size_t{1});
  EXPECT_TRUE(index.Find("없는말") == nullptr);
  EXPECT_EQ(index.Length(0), 5);  // 디스, 스크, 크가, 가득, 참
  // 디스크를 비움 → 디스, 스크, 크를, 비움 / 메모리 부족 → 메모, 모리, 부족
  EXPECT_NEAR(index.AverageLength(), (5 + 4 + 3) / 3.0, 1e-9);
}

TEST(SearchIndex, TfIdfFollowsLectureExample) {
  // 수업 자료의 두 문서 예: "a"는 두 문서에 모두 있어 IDF가 0이 됨
  const SearchIndex index = MakeIndex(
      {"a new car used car car review", "a friend in need is a friend indeed"});
  const std::vector<double> only_a =
      TfIdfCosineRanker().Score(index, {"a"});
  EXPECT_NEAR(only_a[0], 0.0, 1e-12);
  EXPECT_NEAR(only_a[1], 0.0, 1e-12);
  // friend의 TF-IDF는 2/8×log10(2), 나머지 4개 단어는 1/8×log10(2)
  // 코사인 = (2/8) / sqrt((2/8)^2 + 4×(1/8)^2) = 0.7071
  const std::vector<double> friend_scores =
      TfIdfCosineRanker().Score(index, {"friend"});
  EXPECT_NEAR(friend_scores[1], 1.0 / std::sqrt(2.0), 1e-9);
  EXPECT_NEAR(friend_scores[0], 0.0, 1e-12);
}

TEST(SearchIndex, TfCosineOfSameTextIsOne) {
  const SearchIndex index = MakeIndex({"서버 응답 지연", "디스크 가득"});
  const std::vector<double> scores =
      TfCosineRanker().Score(index, {"서버", "응답", "지연"});
  EXPECT_NEAR(scores[0], 1.0, 1e-9);
  EXPECT_NEAR(scores[1], 0.0, 1e-12);
}

TEST(SearchIndex, Bm25SaturatesRepeatedTerms) {
  // b = 0이면 길이 보정 없이 빈도 포화만 봄. 10번 나와도 점수는 (k1+1)배를 넘지 않음
  const SearchIndex index =
      MakeIndex({"오류", "오류 오류 오류 오류 오류 오류 오류 오류 오류 오류",
                 "정상"});
  const std::vector<double> scores = Bm25Ranker(1.2, 0.0).Score(index, {"오류"});
  EXPECT_TRUE(scores[1] > scores[0]);
  EXPECT_TRUE(scores[1] / scores[0] < 2.2);
  EXPECT_NEAR(scores[2], 0.0, 1e-12);
}

TEST(SearchIndex, Bm25PrefersShortFocusedParagraph) {
  const SearchIndex index = MakeIndex(
      {"디스크 용량 부족으로 쓰기 실패",
       "주간 점검 회의에서 여러 안건을 논의함. 배포 일정, 인증서 갱신, "
       "백업 정책, 모니터링 경보 기준, 디스크 교체 예산을 함께 다룸"});
  const std::vector<double> scores =
      Bm25Ranker().Score(index, {"디스", "스크", "용량"});
  EXPECT_TRUE(scores[0] > scores[1]);
}

TEST(SearchIndex, FindsParagraphWithDifferentParticles) {
  const SearchIndex index = MakeIndex(
      {"메모리가 부족해 프로세스가 종료됨", "디스크가 가득 차서 로그를 못 씀",
       "인증서가 만료되어 접속 실패"});
  const std::vector<SearchHit> hits =
      Search(index, Bm25Ranker(), "디스크를 비우는 방법", 3);
  EXPECT_EQ(Ids(hits), std::vector<std::size_t>({1}));
}

TEST(SearchIndex, KeepsOneParagraphPerFile) {
  SearchIndex index;
  index.Add({"a.tdoc", 1, "DB 연결 실패"});
  index.Add({"a.tdoc", 2, "DB 연결 수 초과로 DB 연결 실패"});
  index.Add({"b.tdoc", 1, "DB 복제 지연"});
  const std::vector<SearchHit> hits =
      Search(index, Bm25Ranker(), "DB 연결", 3);
  EXPECT_EQ(hits.size(), std::size_t{2});  // a.tdoc는 한 번만 나옴
  EXPECT_EQ(index.passage(hits[0].id).source, std::string("a.tdoc"));
  EXPECT_EQ(index.passage(hits[1].id).source, std::string("b.tdoc"));
}

TEST(SearchIndex, PassageSumPrefersReportMatchingInSeveralParagraphs) {
  SearchIndex index;
  // a는 한 문단에 두 낱말이 함께, b는 두 문단에 나뉘어 나옴
  index.Add({"a.tdoc", 1, "디스크 로그 기록 점검"});
  index.Add({"a.tdoc", 2, "점검 일정"});
  index.Add({"b.tdoc", 1, "디스크 경보"});
  index.Add({"b.tdoc", 2, "로그 정리"});
  index.Add({"c.tdoc", 1, "배포 일정 공지"});
  const std::vector<double> scores =
      TfIdfCosineRanker().Score(index, index.Tokens("디스크 로그"));
  const std::vector<SearchHit> best =
      terdoc::RankFiles(index, scores, 3, terdoc::FileScore::kBestPassage);
  const std::vector<SearchHit> sum =
      terdoc::RankFiles(index, scores, 3, terdoc::FileScore::kPassageSum);
  EXPECT_EQ(best.size(), std::size_t{2});
  EXPECT_EQ(sum.size(), std::size_t{2});
  if (best.size() != 2 || sum.size() != 2) return;
  // 가장 높은 문단 하나로는 a가 앞서지만 문단 합으로는 b가 앞섬
  EXPECT_EQ(index.passage(best[0].id).source, std::string("a.tdoc"));
  EXPECT_EQ(index.passage(sum[0].id).source, std::string("b.tdoc"));
  // 파일 점수는 문단 점수의 합이고, 보여 줄 문단은 그 파일에서 가장 높은 문단
  EXPECT_NEAR(sum[0].score, scores[2] + scores[3], 1e-12);
  EXPECT_EQ(sum[0].id, std::size_t{2});  // "디스크 경보"
  // limit만큼만 돌려줌
  EXPECT_EQ(terdoc::RankFiles(index, scores, 1, terdoc::FileScore::kPassageSum)
                .size(),
            std::size_t{1});
}

TEST(SearchIndex, ReturnsNothingForUnknownWords) {
  const SearchIndex index = MakeIndex({"디스크 가득"});
  EXPECT_TRUE(Search(index, Bm25Ranker(), "양자 컴퓨터", 3).empty());
  EXPECT_TRUE(Search(index, TfIdfCosineRanker(), "", 3).empty());
}

TEST(SearchIndex, SearchesByChoseong) {
  const SearchIndex index = MakeIndex(
      {"메모리 누수", "디스크 용량 부족, 디스크 교체", "인증서 만료"});
  const std::vector<SearchHit> hits =
      terdoc::SearchChoseong(index, "ㄷㅅㅋ", 3);
  EXPECT_EQ(Ids(hits), std::vector<std::size_t>({1}));
  EXPECT_NEAR(hits[0].score, 2.0, 1e-12);  // 두 번 나옴
  EXPECT_EQ(Ids(terdoc::SearchChoseong(index, "ㅇㅈ ㅅ", 3)),
            std::vector<std::size_t>({2}));  // 띄어쓰기는 무시함
}

TEST(SearchIndex, ReadsTdocAndTextFilesInFolder) {
  namespace fs = std::filesystem;
  const fs::path folder = fs::temp_directory_path() / "terdoc_search_test";
  fs::remove_all(folder);
  fs::create_directories(folder);
  std::string error;
  EXPECT_TRUE(terdoc::SaveDocument((folder / "장애1.tdoc").u8string(),
                                   U"증상\n디스크 가득\n\n조치\n로그 삭제",
                                   error));
  std::ofstream(folder / "memo.txt") << "메모리 부족\n";
  std::ofstream(folder / "image.png") << "not text";
  SearchIndex index;
  EXPECT_EQ(index.AddFolder(folder.u8string()), 2);  // .png는 읽지 않음
  EXPECT_EQ(index.size(), std::size_t{3});
  EXPECT_EQ(index.passage(0).source, std::string("memo.txt"));  // 이름 순서
  EXPECT_EQ(index.passage(2).text, std::string("조치\n로그 삭제"));
  EXPECT_EQ(SearchIndex().AddFolder((folder / "없는폴더").u8string()), -1);
  std::error_code ignored;
  fs::remove_all(folder, ignored);
}
