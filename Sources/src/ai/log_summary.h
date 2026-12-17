// 로그 요약 (기능 8-(3)).
// 로그 구간을 Drain(log_parser.h)으로 묶어 묶음마다 건수를 세고, 구간을
// 앞 절반(평소)과 뒤 절반(장애가 난 쪽)으로 나눠 눈여겨볼 묶음을 고름.
//   새로 나옴: 앞 절반에는 없고 뒤 절반에만 있는 묶음
//   급증:      뒤 절반의 건수가 앞 절반의 3배 이상이고 5건 이상인 묶음
//   오류 수준: 템플릿에 error, fatal, failed 같은 낱말이 든 묶음
//   많음:      위에 해당하는 묶음이 3개보다 적으면 건수가 많은 묶음으로 채움
// 결과는 명령 기록과 같은 해시를 붙인 [로그 요약] 기록으로 문서에 넣음.
//
// 문서에 들어가는 모양:
//   [로그 요약] 2026-12-18 02:14 | app.log 1-5000줄 | 묶음 37개 | 해시 3f2a...
//   | 새로 나옴 | 412건 | 1093줄부터 | write() failed (<*> No space left ...
//   | 급증 ×38 | 95건 | 1088줄부터 | Disk <*> usage <*> over threshold
//   [기록 끝]

#ifndef TERDOC_AI_LOG_SUMMARY_H_
#define TERDOC_AI_LOG_SUMMARY_H_

#include <cstddef>
#include <string>
#include <vector>

namespace terdoc {

// 요약에 넣는 묶음 수
constexpr std::size_t kSummaryItems = 5;

enum class LogFinding { kNew, kSurge, kError, kFrequent };

struct LogSummaryItem {
  LogFinding finding = LogFinding::kFrequent;
  std::string pattern;         // 템플릿
  std::size_t count = 0;       // 구간 전체 건수
  std::size_t early = 0;       // 앞 절반 건수
  std::size_t late = 0;        // 뒤 절반 건수
  std::size_t first_line = 0;  // 처음 나온 줄 번호 (파일 기준, 1부터)
};

struct LogSummary {
  std::size_t lines = 0;   // 묶은 줄 수 (빈 줄 제외)
  std::size_t groups = 0;  // 묶음 수
  std::vector<LogSummaryItem> items;
};

// lines[i]는 파일의 first_line + i번째 줄
LogSummary SummarizeLog(const std::vector<std::string>& lines,
                        std::size_t first_line = 1);

// "새로 나옴", "급증 ×38", "오류 수준", "많음"
std::string FindingLabel(const LogSummaryItem& item);

// 요약을 질의로 쓸 글: 눈여겨볼 묶음의 템플릿에서 <*>를 뺀 낱말들
// (장애 유형 분류와 조치 초안의 질의에 씀)
std::string SummaryQuery(const LogSummary& summary);

// [로그 요약] 기록 글 (마지막 줄바꿈 포함). path와 범위는 머리에 적음
std::string FormatSummaryRecord(const std::string& path, std::size_t first,
                                std::size_t last, const std::string& time,
                                const LogSummary& summary);

// "#경로 [시작-끝]" 입력으로 파일을 읽어 요약 기록을 만듦.
// 범위가 없으면 파일 전체. 실패하면 error에 이유를 적고 false
bool MakeSummaryRecord(const std::string& input, const std::string& time,
                       std::string& record, std::string& error);

}  // namespace terdoc

#endif  // TERDOC_AI_LOG_SUMMARY_H_
