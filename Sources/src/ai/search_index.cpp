#include "ai/search_index.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <set>
#include <system_error>
#include <utility>

#include "ai/tokenizer.h"
#include "file/document_file.h"
#include "text/utf8.h"

namespace terdoc {
namespace {

bool IsBlank(const std::string& line) {
  return line.find_first_not_of(" \t\r") == std::string::npos;
}

// 질의 토큰별 횟수 (색인에 있는 토큰만)
std::map<std::string, int> QueryCounts(const SearchIndex& index,
                                       const std::vector<std::string>& query) {
  std::map<std::string, int> counts;
  for (const std::string& term : query) {
    if (index.Find(term) != nullptr) ++counts[term];
  }
  return counts;
}

// 수업 자료의 IDF = log10(전체 문단 수 / 토큰이 나온 문단 수)
double LectureIdf(const SearchIndex& index, const std::string& term) {
  const std::size_t df = index.DocumentFrequency(term);
  if (df == 0) return 0.0;
  return std::log10(static_cast<double>(index.size()) /
                    static_cast<double>(df));
}

// 코사인 유사도 공통 부분. weight(term, count, length)로 벡터 값을 정함.
template <typename Weight>
std::vector<double> CosineScores(const SearchIndex& index,
                                 const std::vector<std::string>& query,
                                 Weight weight) {
  std::vector<double> scores(index.size(), 0.0);
  const std::map<std::string, int> query_counts = QueryCounts(index, query);
  if (query_counts.empty()) return scores;

  // 문단 벡터의 크기. 모든 토큰을 한 번 훑어 구함
  std::vector<double> norms(index.size(), 0.0);
  for (const auto& [term, postings] : index.postings()) {
    for (const SearchIndex::Posting& posting : postings) {
      const double w = weight(term, posting.count, index.Length(posting.id));
      norms[posting.id] += w * w;
    }
  }

  int query_length = 0;
  for (const auto& entry : query_counts) query_length += entry.second;
  double query_norm = 0.0;
  for (const auto& [term, count] : query_counts) {
    const double q = weight(term, count, query_length);
    query_norm += q * q;
    for (const SearchIndex::Posting& posting : *index.Find(term)) {
      scores[posting.id] +=
          q * weight(term, posting.count, index.Length(posting.id));
    }
  }
  query_norm = std::sqrt(query_norm);
  for (std::size_t id = 0; id < scores.size(); ++id) {
    const double norm = std::sqrt(norms[id]) * query_norm;
    scores[id] = norm > 0.0 ? scores[id] / norm : 0.0;
  }
  return scores;
}


std::string WithoutSpaces(std::string text) {
  text.erase(std::remove(text.begin(), text.end(), ' '), text.end());
  return text;
}

}  // namespace

std::vector<Passage> SplitPassages(const std::string& source,
                                   const std::string& text) {
  std::vector<Passage> passages;
  std::string current;
  auto finish = [&]() {
    if (!current.empty()) {
      passages.push_back(
          {source, static_cast<int>(passages.size()) + 1, current});
    }
    current.clear();
  };
  std::size_t start = 0;
  while (start <= text.size()) {
    std::size_t end = text.find('\n', start);
    if (end == std::string::npos) end = text.size();
    std::string line = text.substr(start, end - start);
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (IsBlank(line)) {
      finish();
    } else {
      if (!current.empty()) current += '\n';
      current += line;
    }
    start = end + 1;
  }
  finish();
  return passages;
}

void SearchIndex::Add(Passage passage) {
  const std::size_t id = passages_.size();
  std::map<std::string, int> counts;
  int length = 0;
  for (const std::string& token : Tokens(passage.text)) {
    ++counts[token];
    ++length;
  }
  for (const auto& [term, count] : counts) {
    postings_[term].push_back({id, count});
  }
  passages_.push_back(std::move(passage));
  lengths_.push_back(length);
  total_length_ += length;
}

int SearchIndex::AddFolder(const std::string& folder) {
  namespace fs = std::filesystem;
  std::error_code error;
  fs::directory_iterator it(fs::u8path(folder), error);
  if (error) return -1;
  std::vector<fs::path> files;
  for (const fs::directory_entry& entry : it) {
    const std::string extension = entry.path().extension().u8string();
    if (entry.is_regular_file(error) &&
        (extension == ".tdoc" || extension == ".txt")) {
      files.push_back(entry.path());
    }
  }
  std::sort(files.begin(), files.end());
  int added = 0;
  for (const fs::path& file : files) {
    std::string text;
    if (file.extension() == ".tdoc") {
      std::u32string body;
      if (LoadDocument(file.u8string(), body) != LoadResult::kOk) continue;
      for (char32_t ch : body) AppendUtf8(ch, text);
    } else {
      std::ifstream in(file, std::ios::binary);
      if (!in) continue;
      text.assign(std::istreambuf_iterator<char>(in),
                  std::istreambuf_iterator<char>());
    }
    for (Passage& passage : SplitPassages(file.filename().u8string(), text)) {
      Add(std::move(passage));
    }
    ++added;
  }
  return added;
}

std::vector<std::string> SearchIndex::Tokens(const std::string& text) const {
  return tokenization_ == Tokenization::kWords ? TokenizeWords(text)
                                               : Tokenize(text);
}

double SearchIndex::AverageLength() const {
  if (passages_.empty()) return 0.0;
  return static_cast<double>(total_length_) /
         static_cast<double>(passages_.size());
}

std::size_t SearchIndex::DocumentFrequency(const std::string& term) const {
  const std::vector<Posting>* postings = Find(term);
  return postings == nullptr ? 0 : postings->size();
}

const std::vector<SearchIndex::Posting>* SearchIndex::Find(
    const std::string& term) const {
  const auto it = postings_.find(term);
  return it == postings_.end() ? nullptr : &it->second;
}

std::vector<double> TfCosineRanker::Score(
    const SearchIndex& index, const std::vector<std::string>& query) const {
  return CosineScores(index, query,
                      [](const std::string&, int count, int length) {
                        return static_cast<double>(count) / length;
                      });
}

std::vector<double> TfIdfCosineRanker::Score(
    const SearchIndex& index, const std::vector<std::string>& query) const {
  return CosineScores(
      index, query, [&index](const std::string& term, int count, int length) {
        return static_cast<double>(count) / length * LectureIdf(index, term);
      });
}

std::vector<double> Bm25Ranker::Score(
    const SearchIndex& index, const std::vector<std::string>& query) const {
  std::vector<double> scores(index.size(), 0.0);
  const double n = static_cast<double>(index.size());
  const double average = index.AverageLength();
  const std::set<std::string> terms(query.begin(), query.end());
  for (const std::string& term : terms) {
    const std::vector<SearchIndex::Posting>* postings = index.Find(term);
    if (postings == nullptr) continue;
    const double df = static_cast<double>(postings->size());
    // 드문 토큰일수록 크고, 늘 0보다 큰 IDF
    const double idf = std::log(1.0 + (n - df + 0.5) / (df + 0.5));
    for (const SearchIndex::Posting& posting : *postings) {
      const double f = posting.count;
      const double length_ratio = index.Length(posting.id) / average;
      scores[posting.id] +=
          idf * f * (k1_ + 1.0) / (f + k1_ * (1.0 - b_ + b_ * length_ratio));
    }
  }
  return scores;
}

std::vector<SearchHit> RankFiles(const SearchIndex& index,
                                 const std::vector<double>& scores,
                                 std::size_t limit, FileScore file_score) {
  // 파일마다 점수와 가장 높은 문단. 파일은 처음 나온 순서(색인에 넣은 이름 순)로 둠
  std::vector<SearchHit> files;
  std::map<std::string, std::size_t> slot;
  for (std::size_t id = 0; id < scores.size(); ++id) {
    if (scores[id] <= 0.0) continue;
    const auto [it, added] =
        slot.emplace(index.passage(id).source, files.size());
    if (added) {
      files.push_back({id, 0.0});
    }
    SearchHit& file = files[it->second];
    if (scores[id] > scores[file.id]) file.id = id;
    file.score = file_score == FileScore::kPassageSum
                     ? file.score + scores[id]
                     : std::max(file.score, scores[id]);
  }
  std::stable_sort(files.begin(), files.end(),
                   [](const SearchHit& a, const SearchHit& b) {
                     return a.score > b.score;
                   });
  if (files.size() > limit) files.resize(limit);
  return files;
}

std::vector<SearchHit> Search(const SearchIndex& index, const Ranker& ranker,
                              const std::string& query, std::size_t limit,
                              FileScore file_score) {
  return RankFiles(index, ranker.Score(index, index.Tokens(query)), limit,
                   file_score);
}

std::vector<SearchHit> SearchChoseong(const SearchIndex& index,
                                      const std::string& query,
                                      std::size_t limit) {
  std::vector<double> scores(index.size(), 0.0);
  const std::string pattern = WithoutSpaces(query);
  if (pattern.empty()) return {};
  for (std::size_t id = 0; id < index.size(); ++id) {
    const std::string initials =
        WithoutSpaces(Choseong(index.passage(id).text));
    for (std::size_t at = initials.find(pattern); at != std::string::npos;
         at = initials.find(pattern, at + pattern.size())) {
      scores[id] += 1.0;
    }
  }
  return RankFiles(index, scores, limit, FileScore::kBestPassage);
}

}  // namespace terdoc
