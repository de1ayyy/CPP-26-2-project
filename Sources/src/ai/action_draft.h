// 근거 검증 조치 초안 (기능 8-(4)).
// 지금 쓰는 보고서의 증상, 로그 요약, 장애 유형으로 질의를 만들고, 비슷한 지난
// 보고서의 "조치" 칸 문장을 MMR로 겹치지 않게 골라 출처와 함께 보여 줌.
// 문장을 새로 만들지 않고 지난 보고서의 문장을 고르기만 하므로 없는 조치를
// 지어내지 않음. 근거 보고서마다 버전 저장소(.versions)의 해시 체인과 마지막
// 버전 해시를 지금 파일과 비교해 검증 상태를 붙이고, 저장 뒤 바뀌었거나 체인이
// 끊긴 근거는 기본으로 뺌.
//
// 검색 색인(search_index.h)은 ReportAssistant 안에 숨겨 두므로, 여기에는 색인을
// 쓰지 않는 부분(문장 나누기, 질의 만들기, MMR, 검증)만 둠.

#ifndef TERDOC_AI_ACTION_DRAFT_H_
#define TERDOC_AI_ACTION_DRAFT_H_

#include <cstddef>
#include <string>
#include <vector>

namespace terdoc {

constexpr std::size_t kDraftSentences = 3;  // 고르는 문장 수
constexpr double kMmrLambda = 0.7;         // 질의와 비슷한 정도의 비중

enum class EvidenceState {
  kVerified,    // 마지막 버전과 지금 파일이 같고 체인이 맞음
  kNoVersions,  // 남긴 버전이 없어 검증할 수 없음
  kChanged,     // 마지막으로 저장한 뒤 파일이 바뀜
  kBroken,      // 버전 목록의 해시 체인이 끊기거나 버전 파일이 바뀜
};

struct Evidence {
  EvidenceState state = EvidenceState::kNoVersions;
  int version = 0;  // 검증한 마지막 버전 번호 (버전이 없으면 0)
};

// "검증됨", "버전 없음", "저장 뒤 바뀜", "체인이 끊김"
std::string EvidenceName(EvidenceState state);

// path 문서의 버전 저장소로 검증 상태를 냄
Evidence CheckEvidence(const std::string& path);

// 초안에 넣을 문장 하나
struct DraftSentence {
  std::string text;          // 지난 보고서의 문장 그대로
  std::string source;        // 파일 이름
  int paragraph = 0;         // 조치 문단 번호 (1부터)
  double relevance = 0.0;    // 질의와 비슷한 정도 (0~1)
  Evidence evidence;
};

struct ActionDraft {
  std::string query;
  std::vector<DraftSentence> sentences;  // 고른 순서
  std::size_t dropped = 0;  // 바뀌었거나 체인이 끊겨 뺀 근거 문단 수
};

// 글을 문장으로 나눔. ". ", "? ", "! "와 줄바꿈에서 끊고, "0.1%"처럼 뒤에
// 빈칸이 없는 마침표에서는 끊지 않음. 앞뒤 빈칸은 지우고 빈 문장은 버림.
std::vector<std::string> SplitSentences(const std::string& text);

// 보고서 칸 제목 줄인지 (증상, 원인, 조치, 재발 방지)
bool IsSectionHeading(const std::string& line);

// 보고서 글에서 heading 줄 다음부터 다음 칸 제목 전까지의 글.
// 제목이 없으면 ""
std::string SectionText(const std::string& text, const std::string& heading);

// 조치 초안의 질의: 문서의 증상 칸(없으면 커서가 있는 문단), 문서 안
// [로그 요약] 기록의 낱말, 장애 유형을 합침. 기록 줄 자체는 증상 글에서 뺌.
std::string DraftQuery(const std::string& document,
                       const std::string& paragraph, const std::string& type);

// 토큰 개수 벡터의 코사인 유사도 (0~1)
double TokenCosine(const std::vector<std::string>& a,
                   const std::vector<std::string>& b);

// MMR(최대 한계 관련성)로 count개를 고름. 다음 문장은
//   λ × relevance[i] − (1 − λ) × (이미 고른 문장과 가장 비슷한 정도)
// 가 가장 큰 것. 같으면 앞의 것. similarity는 문장끼리의 비슷한 정도 표.
std::vector<std::size_t> SelectMmr(
    const std::vector<double>& relevance,
    const std::vector<std::vector<double>>& similarity, std::size_t count,
    double lambda = kMmrLambda);

// 점수 순으로 count개를 고름 (MMR과 비교하는 기준. 같으면 앞의 것)
std::vector<std::size_t> SelectByScore(const std::vector<double>& relevance,
                                       std::size_t count);

// "(출처: r05.tdoc 3번 문단, 2번 버전, 검증됨)",
// 버전이 없으면 "(출처: r11.tdoc 4번 문단, 버전 없음)"
std::string DraftCitation(const DraftSentence& sentence);

// 문서에 넣는 글: 문장 + 빈칸 + 출처
std::string DraftLine(const DraftSentence& sentence);

}  // namespace terdoc

#endif  // TERDOC_AI_ACTION_DRAFT_H_
