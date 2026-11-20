// 제안서의 사전 측정에 사용한 시제품.
// 같은 무작위 삽입을 std::string과 최소 구현 piece table에 실행해 시간을 비교한다.
//
// 빌드: clang++ -std=c++17 -O2 -Wall -Wextra piece_table_bench.cpp -o bench
#include <chrono>
#include <cstddef>
#include <cstdio>
#include <random>
#include <string>
#include <utility>
#include <vector>

namespace {

struct Piece {
  bool in_add_buffer;
  size_t start;
  size_t length;
};

class PieceTable {
 public:
  explicit PieceTable(std::string original)
      : original_(std::move(original)), size_(original_.size()) {
    pieces_.push_back({false, 0, original_.size()});
  }

  void Insert(size_t position, const std::string& text) {
    const Piece inserted{true, add_.size(), text.size()};
    add_ += text;
    size_ += text.size();

    size_t offset = 0;
    for (size_t i = 0; i < pieces_.size(); ++i) {
      const Piece current = pieces_[i];
      if (position > offset + current.length) {
        offset += current.length;
        continue;
      }
      const size_t split = position - offset;
      if (split == 0) {
        pieces_.insert(pieces_.begin() + i, inserted);
      } else if (split == current.length) {
        pieces_.insert(pieces_.begin() + i + 1, inserted);
      } else {
        const Piece left{current.in_add_buffer, current.start, split};
        const Piece right{current.in_add_buffer, current.start + split,
                          current.length - split};
        pieces_[i] = left;
        pieces_.insert(pieces_.begin() + i + 1, {inserted, right});
      }
      return;
    }
  }

  std::string ToString() const {
    std::string result;
    result.reserve(size_);
    for (const Piece& piece : pieces_) {
      const std::string& buffer = piece.in_add_buffer ? add_ : original_;
      result.append(buffer, piece.start, piece.length);
    }
    return result;
  }

  size_t size() const { return size_; }
  size_t piece_count() const { return pieces_.size(); }

 private:
  std::string original_;
  std::string add_;
  std::vector<Piece> pieces_;
  size_t size_;
};

using Clock = std::chrono::steady_clock;

double ToMilliseconds(Clock::duration duration) {
  return std::chrono::duration<double, std::milli>(duration).count();
}

void RunCase(size_t megabytes, int insert_count) {
  const std::string syllable = "\xEA\xB0\x80";  // U+AC00 '가', UTF-8 3바이트.
  const size_t bytes = megabytes * 1000 * 1000;

  std::string document;
  document.reserve(bytes);
  while (document.size() + syllable.size() <= bytes) document += syllable;

  // 두 방식이 같은 위치에 삽입하도록 시드를 고정한다.
  std::mt19937_64 rng(42);
  std::uniform_real_distribution<double> distribution(0.0, 1.0);
  std::vector<double> fractions(insert_count);
  for (double& fraction : fractions) fraction = distribution(rng);

  // 음절 경계에 맞춰 삽입 위치를 계산한다.
  const auto position_of = [&syllable](double fraction, size_t size) {
    return static_cast<size_t>(fraction * (size / syllable.size())) *
           syllable.size();
  };

  std::string plain = document;
  const auto plain_begin = Clock::now();
  for (double fraction : fractions) {
    plain.insert(position_of(fraction, plain.size()), syllable);
  }
  const auto plain_end = Clock::now();

  PieceTable table(document);
  const auto table_begin = Clock::now();
  for (double fraction : fractions) {
    table.Insert(position_of(fraction, table.size()), syllable);
  }
  const auto table_end = Clock::now();

  const double plain_ms = ToMilliseconds(plain_end - plain_begin);
  const double table_ms = ToMilliseconds(table_end - table_begin);
  std::printf(
      "%4zuMB %6d회 | string %10.1f ms | piece table %8.1f ms | %6.0f배 | "
      "조각 %zu개 | 결과 일치 %s\n",
      megabytes, insert_count, plain_ms, table_ms, plain_ms / table_ms,
      table.piece_count(), table.ToString() == plain ? "예" : "아니오");
}

}  // namespace

int main() {
  RunCase(1, 1000);
  RunCase(10, 1000);
  RunCase(10, 10000);
  RunCase(100, 1000);
  return 0;
}
