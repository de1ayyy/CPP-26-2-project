// 문서 내용을 담는 텍스트 버퍼 (piece table).
// 파일에서 읽은 원본은 고치지 않고, 새로 입력한 글자는 추가 버퍼 끝에만 붙임.
// 문서는 두 버퍼의 구간을 가리키는 조각 목록으로 나타냄.

#ifndef TERDOC_EDIT_PIECE_TABLE_H_
#define TERDOC_EDIT_PIECE_TABLE_H_

#include <cstddef>
#include <string>
#include <vector>

namespace terdoc {

class PieceTable {
 public:
  PieceTable() = default;
  explicit PieceTable(std::u32string original);

  // position 위치(글자 단위)에 text를 넣음. position이 길이보다 크면 끝에 넣음.
  void Insert(std::size_t position, const std::u32string& text);
  // position부터 count 글자를 지움.
  void Erase(std::size_t position, std::size_t count);

  // 문서 전체 내용
  std::u32string Text() const;
  std::size_t Length() const { return length_; }
  std::size_t PieceCount() const { return pieces_.size(); }

 private:
  enum class Source { kOriginal, kAdd };
  struct Piece {
    Source source;
    std::size_t start;   // 버퍼 안의 시작 위치
    std::size_t length;  // 글자 수
  };

  const std::u32string& BufferOf(Source source) const {
    return source == Source::kOriginal ? original_ : add_;
  }
  // 추가 버퍼의 맨 끝에서 끝나는 조각이면 true. 이어서 입력한 글자를 붙일 수 있음.
  bool EndsAtAddBuffer(const Piece& piece) const;

  std::u32string original_;
  std::u32string add_;
  std::vector<Piece> pieces_;
  std::size_t length_ = 0;
};

}  // namespace terdoc

#endif  // TERDOC_EDIT_PIECE_TABLE_H_
