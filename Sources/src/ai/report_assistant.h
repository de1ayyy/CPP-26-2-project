// 편집기에서 쓰는 AI 도우미.
// 문서가 있는 폴더의 지난 보고서를 처음 부를 때 색인하고(BM25), 지금 쓰는 문단과
// 비슷한 문단을 찾아 줌. 검색 색인(search_index.h)은 .cpp 안에 숨겨
// 편집기가 검색 구현을 몰라도 되게 함(문서 찾기의 SearchHit과 이름도 겹치지 않음).

#ifndef TERDOC_AI_REPORT_ASSISTANT_H_
#define TERDOC_AI_REPORT_ASSISTANT_H_

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

#include "ai/action_draft.h"

namespace terdoc {

// 비슷한 지난 기록 하나
struct SimilarRecord {
  std::string source;  // 파일 이름
  int paragraph = 0;   // 1부터 세는 문단 번호
  std::string text;    // 문단 내용 (UTF-8)
  double score = 0.0;  // BM25 점수
};

class SearchIndex;

class ReportAssistant {
 public:
  // folder: 지난 보고서(.tdoc·.txt)가 있는 폴더
  // exclude: 결과에서 뺄 파일 이름 (지금 편집 중인 문서)
  ReportAssistant(std::string folder, std::string exclude);
  ~ReportAssistant();
  ReportAssistant(const ReportAssistant&) = delete;
  ReportAssistant& operator=(const ReportAssistant&) = delete;

  // text와 비슷한 문단을 파일마다 하나씩, 점수가 높은 순으로 limit개까지 찾음.
  // 처음 부를 때 폴더를 읽어 색인함. 폴더를 열 수 없으면 error에 적고
  // 빈 목록을 돌려줌.
  std::vector<SimilarRecord> FindSimilar(const std::string& text,
                                         std::size_t limit,
                                         std::string& error);

  // 조치 초안: query와 비슷한 지난 보고서 5개의 "조치" 칸을 문장으로 나눠
  // kDraftSentences개를 고름(use_mmr이 false면 점수 순, 비교용). 보고서 점수는
  // 문단 BM25 점수의 합이고, 관련성은 이를 가장 높은 보고서 점수로 나눈 값임.
  // 저장 뒤 바뀌었거나 체인이 끊긴 근거는 빼고 dropped에 셈. document에 이미
  // 있는 문장은 고르지 않음.
  ActionDraft DraftActions(const std::string& query,
                           const std::string& document, bool use_mmr,
                           std::string& error, double lambda = kMmrLambda);

  const std::string& folder() const { return folder_; }
  // 색인한 문단 수 (아직 색인하지 않았으면 0)
  std::size_t indexed_passages() const;

 private:
  bool EnsureIndex(std::string& error);

  std::string folder_;
  std::string exclude_;
  std::unique_ptr<SearchIndex> index_;  // 처음 찾을 때 만듦
};

// 문단을 인용 글로 바꿈. 줄마다 "> "를 붙이고 끝에 출처를 적음.
// 예: "> 디스크가 꽉 참\n> (출처: r01.tdoc 3번 문단)"
std::string QuoteRecord(const SimilarRecord& record);

}  // namespace terdoc

#endif  // TERDOC_AI_REPORT_ASSISTANT_H_
