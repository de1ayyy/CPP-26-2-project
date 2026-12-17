#include "ai/log_summary.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <utility>

#include "ai/log_parser.h"
#include "file/command_record.h"
#include "text/utf8.h"

namespace terdoc {
namespace {

constexpr std::size_t kSurgeRatio = 3;      // 뒤 절반이 앞 절반의 몇 배면 급증
constexpr std::size_t kSurgeMinimum = 5;    // 급증으로 보는 최소 건수
constexpr std::size_t kFillTo = 3;          // 이보다 적으면 많은 묶음으로 채움
constexpr std::size_t kPatternWidth = 100;  // 기록에 적는 템플릿 글자 수

// 오류를 나타내는 낱말. 토큰을 소문자로 바꾸고 앞뒤 기호를 뗀 뒤 비교함
bool IsErrorToken(const std::string& token) {
  std::string word;
  for (char ch : token) {
    word += static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
  }
  const std::size_t begin = word.find_first_not_of("[(<{\"'*:");
  if (begin == std::string::npos) return false;
  const std::size_t end = word.find_last_not_of("])>}\"'*:,.;!");
  word = word.substr(begin, end - begin + 1);
  static const char* const kWords[] = {
      "error",  "errors",    "fatal",  "critical", "panic",
      "failed", "failure",   "fail",   "denied",   "refused",
      "timeout", "unreachable", "killed"};
  for (const char* known : kWords) {
    if (word == known) return true;
  }
  return word.find("exception") != std::string::npos ||
         word.find("error") != std::string::npos;
}

bool HasErrorWord(const std::vector<std::string>& tokens) {
  return std::any_of(tokens.begin(), tokens.end(), IsErrorToken);
}

// 묶음 번호와 그 줄의 파일 줄 번호를 차례로 받아 요약함
LogSummary Summarize(const LogParser& parser,
                     const std::vector<std::pair<std::size_t, std::size_t>>&
                         entries) {
  LogSummary summary;
  summary.lines = entries.size();
  summary.groups = parser.groups().size();
  std::vector<LogSummaryItem> stats(summary.groups);
  const std::size_t half = entries.size() / 2;  // 앞 절반: [0, half)
  for (std::size_t i = 0; i < entries.size(); ++i) {
    LogSummaryItem& item = stats[entries[i].first];
    if (item.count == 0) item.first_line = entries[i].second;
    ++item.count;
    if (i < half) {
      ++item.early;
    } else {
      ++item.late;
    }
  }

  std::vector<LogSummaryItem> found_new;
  std::vector<LogSummaryItem> surges;
  std::vector<LogSummaryItem> errors;
  std::vector<LogSummaryItem> rest;
  for (std::size_t group = 0; group < stats.size(); ++group) {
    LogSummaryItem item = stats[group];
    item.pattern = parser.Template(group);
    if (half > 0 && item.early == 0 && item.late > 0) {
      item.finding = LogFinding::kNew;
      found_new.push_back(item);
    } else if (item.early > 0 && item.late >= kSurgeMinimum &&
               item.late >= kSurgeRatio * item.early) {
      item.finding = LogFinding::kSurge;
      surges.push_back(item);
    } else if (HasErrorWord(parser.groups()[group].tokens)) {
      item.finding = LogFinding::kError;
      errors.push_back(item);
    } else {
      item.finding = LogFinding::kFrequent;
      rest.push_back(item);
    }
  }
  // 같은 종류 안에서는 건수(급증은 배수)가 큰 것부터. 같으면 먼저 나온 것부터
  auto by_late = [](const LogSummaryItem& a, const LogSummaryItem& b) {
    return a.late != b.late ? a.late > b.late : a.first_line < b.first_line;
  };
  auto by_ratio = [](const LogSummaryItem& a, const LogSummaryItem& b) {
    const std::size_t left = a.late * b.early;
    const std::size_t right = b.late * a.early;
    return left != right ? left > right : a.first_line < b.first_line;
  };
  auto by_count = [](const LogSummaryItem& a, const LogSummaryItem& b) {
    return a.count != b.count ? a.count > b.count
                              : a.first_line < b.first_line;
  };
  std::stable_sort(found_new.begin(), found_new.end(), by_late);
  std::stable_sort(surges.begin(), surges.end(), by_ratio);
  std::stable_sort(errors.begin(), errors.end(), by_count);
  std::stable_sort(rest.begin(), rest.end(), by_count);

  for (const auto* list : {&found_new, &surges, &errors}) {
    for (const LogSummaryItem& item : *list) {
      if (summary.items.size() == kSummaryItems) break;
      summary.items.push_back(item);
    }
  }
  for (const LogSummaryItem& item : rest) {
    if (summary.items.size() >= kFillTo) break;
    summary.items.push_back(item);
  }
  return summary;
}

// 기록에 적는 템플릿: 줄 앞의 시각·장비 이름처럼 <*>만 이어진 머리는 빼고,
// 길면 자름
std::string ClipPattern(const std::string& pattern) {
  std::vector<std::string> tokens = SplitLogTokens(pattern);
  std::size_t skip = 0;
  while (skip + 1 < tokens.size() && tokens[skip] == kWildcard) ++skip;
  const std::string text = JoinLogTokens(
      std::vector<std::string>(tokens.begin() + skip, tokens.end()));
  const std::vector<CodePoint> chars = DecodeUtf8(text);
  if (chars.size() <= kPatternWidth) return text;
  return EncodeUtf8(std::vector<CodePoint>(chars.begin(),
                                           chars.begin() + kPatternWidth)) +
         "…";
}

}  // namespace

LogSummary SummarizeLog(const std::vector<std::string>& lines,
                        std::size_t first_line) {
  LogParser parser;
  std::vector<std::pair<std::size_t, std::size_t>> entries;
  for (std::size_t i = 0; i < lines.size(); ++i) {
    const std::size_t group = parser.Add(lines[i]);
    if (group != LogParser::npos) entries.emplace_back(group, first_line + i);
  }
  return Summarize(parser, entries);
}

std::string FindingLabel(const LogSummaryItem& item) {
  switch (item.finding) {
    case LogFinding::kNew:
      return "새로 나옴";
    case LogFinding::kSurge:
      return "급증 ×" + std::to_string(item.late / item.early);
    case LogFinding::kError:
      return "오류 수준";
    case LogFinding::kFrequent:
      return "많음";
  }
  return "";
}

std::string SummaryQuery(const LogSummary& summary) {
  std::string query;
  for (const LogSummaryItem& item : summary.items) {
    if (item.finding == LogFinding::kFrequent) continue;
    for (const std::string& token : SplitLogTokens(item.pattern)) {
      if (token == kWildcard) continue;
      if (!query.empty()) query += ' ';
      query += token;
    }
  }
  return query;
}

std::string FormatSummaryRecord(const std::string& path, std::size_t first,
                                std::size_t last, const std::string& time,
                                const LogSummary& summary) {
  std::string head = std::string("[로그 요약] ") + time + " | " +
                     CleanRecordLine(path) + " " + std::to_string(first) +
                     "-" + std::to_string(last) + "줄 | 묶음 " +
                     std::to_string(summary.groups) + "개";
  std::vector<std::string> lines;
  for (const LogSummaryItem& item : summary.items) {
    lines.push_back(FindingLabel(item) + " | " + std::to_string(item.count) +
                    "건 | " + std::to_string(item.first_line) + "줄부터 | " +
                    CleanRecordLine(ClipPattern(item.pattern)));
  }
  return SealRecord(head, lines);
}

bool MakeSummaryRecord(const std::string& input, const std::string& time,
                       std::string& record, std::string& error) {
  RecordRequest request;
  if (!ParseRecordRequest(input, request, error)) return false;
  if (!request.summary) {
    error = "로그 요약은 #경로 [시작-끝]으로 입력함";
    return false;
  }
  std::ifstream in(std::filesystem::u8path(request.path), std::ios::binary);
  if (!in) {
    error = "로그 파일을 열 수 없음: " + request.path;
    return false;
  }
  // 한 줄씩 읽어 바로 묶으므로 줄 내용은 쌓아 두지 않음
  LogParser parser;
  std::vector<std::pair<std::size_t, std::size_t>> entries;
  std::string line;
  std::size_t number = 0;
  const bool to_end = request.last == 0;
  while ((to_end || number < request.last) && std::getline(in, line)) {
    ++number;
    if (number < request.first) continue;
    const std::size_t group = parser.Add(line);
    if (group != LogParser::npos) entries.emplace_back(group, number);
  }
  if (number < request.first) {
    error = request.path + "은 " + std::to_string(number) + "줄뿐임";
    return false;
  }
  if (entries.empty()) {
    error = "요약할 줄이 없음: " + request.path;
    return false;
  }
  const LogSummary summary = Summarize(parser, entries);
  record = FormatSummaryRecord(request.path, request.first, number, time,
                               summary);
  return true;
}

}  // namespace terdoc
