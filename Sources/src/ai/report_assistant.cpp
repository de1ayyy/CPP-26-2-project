#include "ai/report_assistant.h"

#include <algorithm>
#include <filesystem>
#include <map>
#include <utility>

#include "ai/search_index.h"

namespace terdoc {
namespace {

constexpr std::size_t kDraftReports = 5;  // 조치 문장을 가져올 보고서 수

std::string FirstLine(const std::string& text, std::string& rest) {
  const std::size_t newline = text.find('\n');
  rest = newline == std::string::npos ? "" : text.substr(newline + 1);
  std::string line = text.substr(0, newline);
  if (!line.empty() && line.back() == '\r') line.pop_back();
  return line;
}

// source 보고서의 "조치" 칸 글과 문단 번호. 제목과 글이 한 문단에 있거나
// (제목 줄 다음 줄부터 글), 양식처럼 제목만 있는 문단 다음 문단에 있음
bool FindActionSection(const SearchIndex& index, const std::string& source,
                       std::string& text, int& paragraph) {
  for (std::size_t id = 0; id < index.size(); ++id) {
    const Passage& passage = index.passage(id);
    if (passage.source != source) continue;
    std::string rest;
    if (FirstLine(passage.text, rest) != "조치") continue;
    if (rest.find_first_not_of(" \t\r\n") != std::string::npos) {
      text = rest;
      paragraph = passage.paragraph;
      return true;
    }
    if (id + 1 < index.size()) {
      const Passage& next = index.passage(id + 1);
      std::string ignored;
      if (next.source == source &&
          !IsSectionHeading(FirstLine(next.text, ignored))) {
        text = next.text;
        paragraph = next.paragraph;
        return true;
      }
    }
    return false;
  }
  return false;
}

}  // namespace

ReportAssistant::ReportAssistant(std::string folder, std::string exclude)
    : folder_(std::move(folder)), exclude_(std::move(exclude)) {}

ReportAssistant::~ReportAssistant() = default;

std::size_t ReportAssistant::indexed_passages() const {
  return index_ ? index_->size() : 0;
}

bool ReportAssistant::EnsureIndex(std::string& error) {
  if (index_) return true;
  auto index = std::make_unique<SearchIndex>(Tokenization::kBigrams);
  if (index->AddFolder(folder_) < 0) {
    error = "보고서 폴더를 열 수 없음: " + folder_;
    return false;
  }
  index_ = std::move(index);
  return true;
}

std::vector<SimilarRecord> ReportAssistant::FindSimilar(
    const std::string& text, std::size_t limit, std::string& error) {
  std::vector<SimilarRecord> records;
  if (limit == 0 || !EnsureIndex(error)) return records;
  // 지금 문서도 폴더에 있으면 결과에 나오므로 하나 더 찾고 뺌.
  // 점수는 12/17 다시 평가(질의 40개 5겹 교차 검증)에서 고른 음절 2-gram +
  // TF-IDF 코사인 + 문단 합
  const TfIdfCosineRanker ranker;
  for (const SearchHit& hit : Search(*index_, ranker, text, limit + 1)) {
    const Passage& passage = index_->passage(hit.id);
    if (passage.source == exclude_) continue;
    if (records.size() == limit) break;
    records.push_back({passage.source, passage.paragraph, passage.text,
                       hit.score});
  }
  return records;
}

ActionDraft ReportAssistant::DraftActions(const std::string& query,
                                          const std::string& document,
                                          bool use_mmr, std::string& error,
                                          double lambda) {
  ActionDraft draft;
  draft.query = query;
  if (!EnsureIndex(error)) return draft;
  // 조치는 장애 전체에 대한 것이므로 보고서의 모든 문단 점수를 더해 보고서
  // 점수로 씀
  const std::vector<double> scores =
      Bm25Ranker().Score(*index_, index_->Tokens(query));
  std::map<std::string, double> by_source;
  for (std::size_t id = 0; id < scores.size(); ++id) {
    const std::string& source = index_->passage(id).source;
    if (scores[id] > 0.0 && source != exclude_) by_source[source] += scores[id];
  }
  std::vector<std::pair<std::string, double>> reports(by_source.begin(),
                                                      by_source.end());
  std::stable_sort(reports.begin(), reports.end(),
                   [](const auto& a, const auto& b) {
                     return a.second > b.second;
                   });
  if (reports.size() > kDraftReports) reports.resize(kDraftReports);
  std::vector<DraftSentence> candidates;
  for (const auto& [source, score] : reports) {
    const double top = reports.front().second;
    std::string text;
    int paragraph = 0;
    if (!FindActionSection(*index_, source, text, paragraph)) continue;
    const Evidence evidence = CheckEvidence(
        (std::filesystem::u8path(folder_) / std::filesystem::u8path(source))
            .u8string());
    if (evidence.state == EvidenceState::kChanged ||
        evidence.state == EvidenceState::kBroken) {
      ++draft.dropped;
      continue;
    }
    for (std::string& sentence : SplitSentences(text)) {
      if (document.find(sentence) != std::string::npos) continue;
      candidates.push_back(
          {std::move(sentence), source, paragraph, score / top, evidence});
    }
  }
  std::vector<double> relevance;
  std::vector<std::vector<std::string>> tokens;
  for (const DraftSentence& candidate : candidates) {
    relevance.push_back(candidate.relevance);
    tokens.push_back(index_->Tokens(candidate.text));
  }
  std::vector<std::vector<double>> similarity(
      candidates.size(), std::vector<double>(candidates.size(), 0.0));
  for (std::size_t i = 0; i < candidates.size(); ++i) {
    for (std::size_t j = 0; j < i; ++j) {
      similarity[i][j] = similarity[j][i] = TokenCosine(tokens[i], tokens[j]);
    }
  }
  const std::vector<std::size_t> chosen =
      use_mmr ? SelectMmr(relevance, similarity, kDraftSentences, lambda)
              : SelectByScore(relevance, kDraftSentences);
  for (std::size_t i : chosen) draft.sentences.push_back(candidates[i]);
  return draft;
}

std::string QuoteRecord(const SimilarRecord& record) {
  std::string quote = "> ";
  for (char ch : record.text) {
    if (ch == '\r') continue;
    quote += ch;
    if (ch == '\n') quote += "> ";
  }
  // 문단 끝의 줄바꿈 때문에 생긴 빈 "> "는 지움
  while (quote.size() >= 3 && quote.compare(quote.size() - 3, 3, "\n> ") == 0) {
    quote.erase(quote.size() - 3);
  }
  return quote + "\n> (출처: " + record.source + " " +
         std::to_string(record.paragraph) + "번 문단)";
}

}  // namespace terdoc
