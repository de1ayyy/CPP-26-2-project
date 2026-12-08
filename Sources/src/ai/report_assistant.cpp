#include "ai/report_assistant.h"

#include <utility>

#include "ai/search_index.h"

namespace terdoc {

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
  // 지금 문서도 폴더에 있으면 결과에 나오므로 하나 더 찾고 뺌
  const Bm25Ranker ranker;
  for (const SearchHit& hit : Search(*index_, ranker, text, limit + 1)) {
    const Passage& passage = index_->passage(hit.id);
    if (passage.source == exclude_) continue;
    if (records.size() == limit) break;
    records.push_back({passage.source, passage.paragraph, passage.text,
                       hit.score});
  }
  return records;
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
