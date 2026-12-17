#include "edit/piece_table.h"

#include <algorithm>
#include <utility>

namespace terdoc {

PieceTable::PieceTable(std::u32string original)
    : original_(std::move(original)), length_(original_.size()) {
  if (length_ > 0) pieces_.push_back({Source::kOriginal, 0, length_});
}

bool PieceTable::EndsAtAddBuffer(const Piece& piece) const {
  return piece.source == Source::kAdd &&
         piece.start + piece.length == add_.size();
}

void PieceTable::Insert(std::size_t position, const std::u32string& text) {
  if (text.empty()) return;
  position = std::min(position, length_);
  const bool continues = !pieces_.empty() && position > 0;
  const Piece added{Source::kAdd, add_.size(), text.size()};

  // 넣을 위치가 들어 있는 조각을 찾음
  std::size_t index = 0;
  std::size_t offset = position;
  while (index < pieces_.size() && offset > pieces_[index].length) {
    offset -= pieces_[index].length;
    ++index;
  }

  if (continues && index < pieces_.size() &&
      offset == pieces_[index].length && EndsAtAddBuffer(pieces_[index])) {
    // 방금 입력한 글자 바로 뒤에 이어서 입력함: 조각을 늘리기만 함
    pieces_[index].length += text.size();
  } else if (index == pieces_.size() || offset == pieces_[index].length) {
    pieces_.insert(pieces_.begin() + static_cast<std::ptrdiff_t>(
                                         std::min(index + 1, pieces_.size())),
                   added);
  } else if (offset == 0) {
    pieces_.insert(pieces_.begin() + static_cast<std::ptrdiff_t>(index),
                   added);
  } else {
    // 조각 가운데에 넣음: 조각을 둘로 나누고 그 사이에 새 조각을 끼움
    const Piece whole = pieces_[index];
    const Piece left{whole.source, whole.start, offset};
    const Piece right{whole.source, whole.start + offset,
                      whole.length - offset};
    pieces_[index] = left;
    pieces_.insert(pieces_.begin() + static_cast<std::ptrdiff_t>(index) + 1,
                   {added, right});
  }
  add_ += text;
  length_ += text.size();
  if (record_changes_) changes_.push_back({true, position, text, 0});
}

void PieceTable::Erase(std::size_t position, std::size_t count) {
  if (position >= length_ || count == 0) return;
  const std::size_t end = std::min(length_, position + count);
  std::vector<Piece> kept;
  std::size_t piece_start = 0;
  for (const Piece& piece : pieces_) {
    const std::size_t piece_end = piece_start + piece.length;
    if (piece_end <= position || piece_start >= end) {
      kept.push_back(piece);  // 지우는 범위 밖의 조각
    } else {
      if (piece_start < position) {  // 앞부분은 남김
        kept.push_back({piece.source, piece.start, position - piece_start});
      }
      if (piece_end > end) {  // 뒷부분은 남김
        const std::size_t cut = end - piece_start;
        kept.push_back({piece.source, piece.start + cut, piece.length - cut});
      }
    }
    piece_start = piece_end;
  }
  pieces_ = std::move(kept);
  length_ -= end - position;
  if (record_changes_) {
    changes_.push_back({false, position, U"", end - position});
  }
}

std::vector<BufferChange> PieceTable::TakeChanges() {
  std::vector<BufferChange> taken = std::move(changes_);
  changes_.clear();
  return taken;
}

std::u32string PieceTable::Text(std::size_t spare) const {
  std::u32string text;
  text.reserve(length_ + spare);
  for (const Piece& piece : pieces_) {
    text.append(BufferOf(piece.source), piece.start, piece.length);
  }
  return text;
}

}  // namespace terdoc
