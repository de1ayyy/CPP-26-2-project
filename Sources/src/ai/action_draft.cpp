#include "ai/action_draft.h"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <map>
#include <sstream>

#include "file/command_record.h"
#include "file/document_file.h"
#include "file/version_store.h"

namespace terdoc {
namespace {

constexpr const char* kHeadings[] = {"증상", "원인", "조치", "재발 방지"};
constexpr char kSummaryMark[] = "[로그 요약] ";

std::string Trim(const std::string& text) {
  const std::size_t begin = text.find_first_not_of(" \t\r\n");
  if (begin == std::string::npos) return "";
  const std::size_t end = text.find_last_not_of(" \t\r\n");
  return text.substr(begin, end - begin + 1);
}

std::vector<std::string> Lines(const std::string& text) {
  std::vector<std::string> lines;
  std::istringstream in(text);
  std::string line;
  while (std::getline(in, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    lines.push_back(line);
  }
  return lines;
}

void Append(const std::string& words, std::string& query) {
  if (words.empty()) return;
  if (!query.empty()) query += ' ';
  query += words;
}

// 요약 기록의 본문 줄 "| 새로 나옴 | 161건 | 704줄부터 | 템플릿"에서 템플릿의
// 낱말을 꺼냄. "많음" 줄과 <*>는 뺌
std::string SummaryWords(const std::string& line) {
  if (line.compare(0, 2, "| ") != 0) return "";
  std::size_t at = 2;
  std::string label;
  for (int field = 0; field < 3; ++field) {
    const std::size_t bar = line.find(" | ", at);
    if (bar == std::string::npos) return "";
    if (field == 0) label = line.substr(at, bar - at);
    at = bar + 3;
  }
  if (label == "많음") return "";
  std::string words;
  std::istringstream in(line.substr(at));
  std::string token;
  while (in >> token) {
    if (token.find("<*>") != std::string::npos) continue;
    Append(token, words);
  }
  return words;
}

// 증상 글에서 기록 줄을 빼고, 로그 요약 기록의 낱말은 summary에 모음
std::string WithoutRecords(const std::string& text, std::string& summary) {
  std::string kept;
  bool in_record = false;
  bool in_summary = false;
  for (const std::string& line : Lines(text)) {
    if (IsRecordHead(line)) {
      in_record = true;
      in_summary = line.compare(0, sizeof(kSummaryMark) - 1, kSummaryMark) == 0;
      continue;
    }
    if (in_record) {
      if (IsRecordEnd(line)) {
        in_record = false;
      } else if (in_summary) {
        Append(SummaryWords(line), summary);
      }
      continue;
    }
    if (!kept.empty()) kept += '\n';
    kept += line;
  }
  return kept;
}

}  // namespace

std::string EvidenceName(EvidenceState state) {
  switch (state) {
    case EvidenceState::kVerified:
      return "검증됨";
    case EvidenceState::kNoVersions:
      return "버전 없음";
    case EvidenceState::kChanged:
      return "저장 뒤 바뀜";
    case EvidenceState::kBroken:
      return "체인이 끊김";
  }
  return "";
}

Evidence CheckEvidence(const std::string& path) {
  Evidence evidence;
  const VersionStore store(path);
  std::vector<VersionInfo> versions;
  std::string error;
  if (!store.List(versions, error)) {
    evidence.state = EvidenceState::kBroken;  // 목록 줄이 깨져 읽을 수 없음
    return evidence;
  }
  if (versions.empty()) return evidence;
  VerifyReport report;
  if (!store.Verify(report, error) || !report.ok()) {
    evidence.state = EvidenceState::kBroken;
    return evidence;
  }
  std::u32string text;
  if (LoadDocument(path, text) != LoadResult::kOk ||
      TextHash(text) != versions.back().hash) {
    evidence.state = EvidenceState::kChanged;
    return evidence;
  }
  evidence.state = EvidenceState::kVerified;
  evidence.version = versions.back().number;
  return evidence;
}

std::vector<std::string> SplitSentences(const std::string& text) {
  std::vector<std::string> sentences;
  std::string current;
  auto finish = [&]() {
    std::string sentence = Trim(current);
    if (!sentence.empty()) sentences.push_back(std::move(sentence));
    current.clear();
  };
  for (std::size_t i = 0; i < text.size(); ++i) {
    const char ch = text[i];
    if (ch == '\n' || ch == '\r') {
      finish();
      continue;
    }
    current += ch;
    const bool end_mark = ch == '.' || ch == '?' || ch == '!';
    const bool next_blank = i + 1 == text.size() || text[i + 1] == ' ' ||
                            text[i + 1] == '\n' || text[i + 1] == '\r' ||
                            text[i + 1] == '\t';
    if (end_mark && next_blank) finish();
  }
  finish();
  return sentences;
}

bool IsSectionHeading(const std::string& line) {
  const std::string trimmed = Trim(line);
  for (const char* heading : kHeadings) {
    if (trimmed == heading) return true;
  }
  return false;
}

std::string SectionText(const std::string& text, const std::string& heading) {
  std::string section;
  bool inside = false;
  bool found = false;
  for (const std::string& line : Lines(text)) {
    if (IsSectionHeading(line)) {
      inside = Trim(line) == heading;
      found = found || inside;
      continue;
    }
    if (!inside) continue;
    if (!section.empty()) section += '\n';
    section += line;
  }
  return found ? Trim(section) : "";
}

std::string DraftQuery(const std::string& document,
                       const std::string& paragraph, const std::string& type) {
  std::string symptom = SectionText(document, "증상");
  if (symptom.empty()) symptom = paragraph;
  std::string ignored;
  std::string query = Trim(WithoutRecords(symptom, ignored));
  // 요약 기록은 증상 칸 밖에 있어도 씀
  std::string summary;
  WithoutRecords(document, summary);
  Append(summary, query);
  Append(type, query);
  return query;
}

double TokenCosine(const std::vector<std::string>& a,
                   const std::vector<std::string>& b) {
  if (a.empty() || b.empty()) return 0.0;
  std::map<std::string, double> left;
  std::map<std::string, double> right;
  for (const std::string& token : a) left[token] += 1.0;
  for (const std::string& token : b) right[token] += 1.0;
  double dot = 0.0;
  double left_norm = 0.0;
  double right_norm = 0.0;
  for (const auto& [token, count] : left) {
    left_norm += count * count;
    const auto it = right.find(token);
    if (it != right.end()) dot += count * it->second;
  }
  for (const auto& [token, count] : right) right_norm += count * count;
  return dot / (std::sqrt(left_norm) * std::sqrt(right_norm));
}

std::vector<std::size_t> SelectMmr(
    const std::vector<double>& relevance,
    const std::vector<std::vector<double>>& similarity, std::size_t count,
    double lambda) {
  std::vector<std::size_t> chosen;
  std::vector<bool> used(relevance.size(), false);
  while (chosen.size() < count && chosen.size() < relevance.size()) {
    std::size_t best = relevance.size();
    double best_score = 0.0;
    for (std::size_t i = 0; i < relevance.size(); ++i) {
      if (used[i]) continue;
      double overlap = 0.0;
      for (std::size_t j : chosen) {
        overlap = std::max(overlap, similarity[i][j]);
      }
      const double score = lambda * relevance[i] - (1.0 - lambda) * overlap;
      if (best == relevance.size() || score > best_score) {
        best = i;
        best_score = score;
      }
    }
    used[best] = true;
    chosen.push_back(best);
  }
  return chosen;
}

std::vector<std::size_t> SelectByScore(const std::vector<double>& relevance,
                                       std::size_t count) {
  std::vector<std::size_t> order(relevance.size());
  std::iota(order.begin(), order.end(), 0);
  std::stable_sort(order.begin(), order.end(),
                   [&](std::size_t a, std::size_t b) {
                     return relevance[a] > relevance[b];
                   });
  if (order.size() > count) order.resize(count);
  return order;
}

std::string DraftCitation(const DraftSentence& sentence) {
  std::string citation = "(출처: " + sentence.source + " " +
                         std::to_string(sentence.paragraph) + "번 문단, ";
  if (sentence.evidence.version > 0) {
    citation += std::to_string(sentence.evidence.version) + "번 버전, ";
  }
  return citation + EvidenceName(sentence.evidence.state) + ")";
}

std::string DraftLine(const DraftSentence& sentence) {
  return sentence.text + " " + DraftCitation(sentence);
}

}  // namespace terdoc
