#include "edit/text_search.h"

namespace terdoc {

std::optional<SearchHit> FindNext(const std::u32string& text,
                                  const std::u32string& query,
                                  std::size_t from) {
  if (query.empty() || query.size() > text.size()) return std::nullopt;
  if (from > text.size()) from = text.size();
  std::size_t found = text.find(query, from);
  if (found != std::u32string::npos) return SearchHit{found, false};
  // 처음부터 다시 찾되, 앞에서 이미 본 곳까지만 봄
  found = text.find(query);
  if (found != std::u32string::npos && found < from) {
    return SearchHit{found, true};
  }
  return std::nullopt;
}

std::optional<SearchHit> FindPrevious(const std::u32string& text,
                                      const std::u32string& query,
                                      std::size_t before) {
  if (query.empty() || query.size() > text.size()) return std::nullopt;
  if (before > 0) {
    // rfind는 시작 위치가 before - 1 이하인 것 중 마지막을 찾음
    const std::size_t found = text.rfind(query, before - 1);
    if (found != std::u32string::npos) return SearchHit{found, false};
  }
  const std::size_t found = text.rfind(query);
  if (found != std::u32string::npos && found >= before) {
    return SearchHit{found, true};
  }
  return std::nullopt;
}

std::size_t CountMatches(const std::u32string& text,
                         const std::u32string& query) {
  if (query.empty()) return 0;
  std::size_t count = 0;
  for (std::size_t found = text.find(query); found != std::u32string::npos;
       found = text.find(query, found + 1)) {
    ++count;
  }
  return count;
}

std::size_t MatchIndex(const std::u32string& text,
                       const std::u32string& query, std::size_t position) {
  if (query.empty() || position > text.size() ||
      text.compare(position, query.size(), query) != 0) {
    return 0;
  }
  return CountMatches(text.substr(0, position + query.size()), query);
}

std::vector<std::size_t> FindAll(const std::u32string& text,
                                 const std::u32string& query) {
  std::vector<std::size_t> positions;
  if (query.empty()) return positions;
  for (std::size_t found = text.find(query); found != std::u32string::npos;
       found = text.find(query, found + query.size())) {
    positions.push_back(found);
  }
  return positions;
}

}  // namespace terdoc
