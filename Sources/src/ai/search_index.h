// 지난 장애 보고서에서 비슷한 문단을 찾는 검색 색인 (RAG의 검색 단계).
//
// 수업(14-1)의 문서 검색은 문서마다 어휘 전체 길이의 TF 벡터를 만들고 질의와
// 코사인 유사도를 계산함. 여기서는 이를 응용해
//   - 보고서를 문단 단위로 나눠 어느 문단이 비슷한지 알려 주고,
//   - 역색인(토큰 → 그 토큰이 나온 문단 목록)으로 질의 토큰이 나온 문단만 계산하고,
//   - 점수 계산 방법을 Ranker 부모 클래스로 묶어 TF·TF-IDF 코사인(수업 방식)과
//     BM25를 같은 질의로 비교할 수 있게 함.

#ifndef TERDOC_AI_SEARCH_INDEX_H_
#define TERDOC_AI_SEARCH_INDEX_H_

#include <cstddef>
#include <string>
#include <unordered_map>
#include <vector>

namespace terdoc {

// 검색 단위인 문단 하나
struct Passage {
  std::string source;  // 문단이 나온 파일 이름
  int paragraph = 0;   // 파일 안에서 1부터 세는 문단 번호
  std::string text;
};

// 글을 빈 줄 기준으로 문단으로 나눔. 공백뿐인 문단은 버림.
std::vector<Passage> SplitPassages(const std::string& source,
                                   const std::string& text);

// 문단과 질의를 토큰으로 나누는 방법
enum class Tokenization {
  kWords,    // 수업 방식: 공백 기준 낱말
  kBigrams,  // 한글 음절 2-gram + 영문 단어 (tokenizer.h)
};

class SearchIndex {
 public:
  explicit SearchIndex(Tokenization tokenization = Tokenization::kBigrams)
      : tokenization_(tokenization) {}

  // 토큰 하나가 나온 문단과 그 문단 안에서 나온 횟수
  struct Posting {
    std::size_t id;
    int count;
  };
  using PostingMap = std::unordered_map<std::string, std::vector<Posting>>;

  // 문단을 토큰으로 나눠 색인에 넣음
  void Add(Passage passage);
  // 폴더의 .tdoc·.txt 파일을 모두 문단으로 나눠 넣음. 읽은 파일 수를 반환하고,
  // 폴더를 열 수 없으면 -1을 반환함. 파일 이름 순서로 넣어 결과가 늘 같음.
  int AddFolder(const std::string& folder);

  // 색인과 같은 방법으로 글을 토큰으로 나눔 (질의에 씀)
  std::vector<std::string> Tokens(const std::string& text) const;
  Tokenization tokenization() const { return tokenization_; }

  std::size_t size() const { return passages_.size(); }
  const Passage& passage(std::size_t id) const { return passages_[id]; }
  // 문단의 토큰 수
  int Length(std::size_t id) const { return lengths_[id]; }
  double AverageLength() const;
  // 토큰이 나온 문단 수 (DF)
  std::size_t DocumentFrequency(const std::string& term) const;
  // 토큰이 나온 문단 목록. 없으면 nullptr
  const std::vector<Posting>* Find(const std::string& term) const;
  const PostingMap& postings() const { return postings_; }

 private:
  Tokenization tokenization_;
  std::vector<Passage> passages_;
  std::vector<int> lengths_;
  PostingMap postings_;
  long long total_length_ = 0;
};

// 질의와 문단의 점수를 매기는 방법. 자식 클래스가 방법마다 Score를 구현함.
class Ranker {
 public:
  virtual ~Ranker() = default;
  virtual std::string Name() const = 0;
  // 문단마다 점수를 매김. 반환 크기는 index.size()
  virtual std::vector<double> Score(
      const SearchIndex& index,
      const std::vector<std::string>& query) const = 0;
};

// 수업 방식 1: TF(출현 횟수 / 전체 토큰 수) 벡터의 코사인 유사도
class TfCosineRanker : public Ranker {
 public:
  std::string Name() const override { return "TF 코사인"; }
  std::vector<double> Score(
      const SearchIndex& index,
      const std::vector<std::string>& query) const override;
};

// 수업 방식 2: TF × IDF(log10(전체 문단 수 / 나온 문단 수)) 벡터의 코사인 유사도
class TfIdfCosineRanker : public Ranker {
 public:
  std::string Name() const override { return "TF-IDF 코사인"; }
  std::vector<double> Score(
      const SearchIndex& index,
      const std::vector<std::string>& query) const override;
};

// BM25: 같은 토큰이 여러 번 나와도 점수가 끝없이 커지지 않고(k1),
// 긴 문단이 유리하지 않도록 길이를 보정함(b).
class Bm25Ranker : public Ranker {
 public:
  explicit Bm25Ranker(double k1 = 1.2, double b = 0.75) : k1_(k1), b_(b) {}
  std::string Name() const override { return "BM25"; }
  std::vector<double> Score(
      const SearchIndex& index,
      const std::vector<std::string>& query) const override;

 private:
  double k1_;
  double b_;
};

struct SearchHit {
  std::size_t id;  // 파일에서 점수가 가장 높은 문단 (SearchIndex::passage로 봄)
  double score;    // 파일의 점수 (FileScore로 정함)
};

// 파일(보고서)의 순위를 문단 점수로 정하는 방법
enum class FileScore {
  kBestPassage,  // 가장 높은 문단 하나의 점수
  kPassageSum,   // 파일 안 문단 점수의 합 (증상, 원인, 조치에 질의 낱말이 고루
                 // 나온 보고서가 한 문단에만 많이 나온 보고서보다 앞섬)
};

// 문단 점수로 파일 순위를 정해 limit개를 돌려줌 (점수 0인 문단은 뺌).
// 파일마다 점수가 가장 높은 문단 하나를 함께 돌려줌.
std::vector<SearchHit> RankFiles(const SearchIndex& index,
                                 const std::vector<double>& scores,
                                 std::size_t limit, FileScore file_score);

// 질의를 색인과 같은 방법으로 나눠 비슷한 파일 limit개를 돌려줌.
// 12/17 다시 평가에서 문단 합이 P@1을 높여 기본으로 씀(4장 6)).
std::vector<SearchHit> Search(const SearchIndex& index, const Ranker& ranker,
                              const std::string& query, std::size_t limit,
                              FileScore file_score = FileScore::kPassageSum);

// 초성 검색. "ㄷㅅㅋ"처럼 초성만 넣으면 초성이 이어서 나오는 문단을 찾음.
// 점수는 문단 안에서 나온 횟수. 같은 파일에서는 한 문단만 남김.
std::vector<SearchHit> SearchChoseong(const SearchIndex& index,
                                      const std::string& query,
                                      std::size_t limit);

}  // namespace terdoc

#endif  // TERDOC_AI_SEARCH_INDEX_H_
