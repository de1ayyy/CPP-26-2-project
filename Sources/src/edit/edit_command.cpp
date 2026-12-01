#include "edit/edit_command.h"

#include <utility>

namespace terdoc {
namespace {

bool IsSpace(char32_t ch) { return ch == U' ' || ch == U'\t'; }

}  // namespace

InsertCommand::InsertCommand(std::size_t position, std::u32string text)
    : position_(position), text_(std::move(text)) {}

std::size_t InsertCommand::Apply(PieceTable& buffer) const {
  buffer.Insert(position_, text_);
  return position_ + text_.size();
}

std::size_t InsertCommand::Undo(PieceTable& buffer) const {
  buffer.Erase(position_, text_.size());
  return position_;
}

bool InsertCommand::Merge(const EditCommand& next) {
  const auto* insert = dynamic_cast<const InsertCommand*>(&next);
  // 바로 뒤에 한 글자씩 이어서 입력한 경우만 합침. 붙여넣기와 줄바꿈은 따로 둠.
  if (insert == nullptr || insert->text_.size() != 1 ||
      insert->position_ != position_ + text_.size()) {
    return false;
  }
  const char32_t ch = insert->text_[0];
  // 단어 하나와 그 뒤의 공백까지를 한 단계로 묶음
  const char32_t last = text_.back();
  if (ch == U'\n' || last == U'\n' || (!IsSpace(ch) && IsSpace(last))) {
    return false;
  }
  text_ += ch;
  return true;
}

EraseCommand::EraseCommand(std::size_t position, std::u32string text,
                           std::size_t cursor)
    : position_(position), text_(std::move(text)), cursor_(cursor) {}

std::size_t EraseCommand::Apply(PieceTable& buffer) const {
  buffer.Erase(position_, text_.size());
  return position_;
}

std::size_t EraseCommand::Undo(PieceTable& buffer) const {
  buffer.Insert(position_, text_);
  return cursor_;
}

bool EraseCommand::Merge(const EditCommand& next) {
  const auto* erase = dynamic_cast<const EraseCommand*>(&next);
  if (erase == nullptr || erase->text_.size() != 1) return false;
  const bool backspace = erase->cursor_ == position_ &&
                         erase->position_ + 1 == position_ &&
                         cursor_ == position_ + text_.size();
  const bool forward = erase->cursor_ == position_ &&
                       erase->position_ == position_ && cursor_ == position_;
  if (backspace) {  // Backspace를 이어서 누름: 앞쪽으로 넓힘
    position_ = erase->position_;
    text_.insert(0, erase->text_);
    return true;
  }
  if (forward) {  // Delete를 이어서 누름: 뒤쪽으로 넓힘
    text_ += erase->text_;
    return true;
  }
  return false;
}

ReplaceCommand::ReplaceCommand(std::vector<std::size_t> positions,
                               std::u32string from, std::u32string to)
    : positions_(std::move(positions)),
      from_(std::move(from)),
      to_(std::move(to)) {}

std::size_t ReplaceCommand::Apply(PieceTable& buffer) const {
  if (positions_.empty()) return 0;
  // 뒤에서부터 바꾸면 앞쪽 위치가 밀리지 않음
  for (auto it = positions_.rbegin(); it != positions_.rend(); ++it) {
    buffer.Erase(*it, from_.size());
    buffer.Insert(*it, to_);
  }
  // 마지막 위치는 앞에서 바꾼 만큼 길이가 달라짐
  const std::size_t before = positions_.size() - 1;
  return positions_.back() + before * to_.size() - before * from_.size() +
         to_.size();
}

std::size_t ReplaceCommand::Undo(PieceTable& buffer) const {
  if (positions_.empty()) return 0;
  // 바꾼 뒤 문서에서 k번째 위치는 앞에서 k번 바꾼 만큼 밀려 있음
  for (std::size_t k = positions_.size(); k-- > 0;) {
    const std::size_t at = positions_[k] + k * to_.size() - k * from_.size();
    buffer.Erase(at, to_.size());
    buffer.Insert(at, from_);
  }
  return positions_.front();
}

bool ReplaceCommand::Merge(const EditCommand& /*next*/) {
  return false;  // 바꾸기는 언제나 따로 되돌림
}

std::size_t UndoHistory::Execute(std::unique_ptr<EditCommand> command,
                                 PieceTable& buffer) {
  const std::size_t cursor = command->Apply(buffer);
  undone_.clear();
  if (!sealed_ && !done_.empty() && done_.back()->Merge(*command)) {
    return cursor;
  }
  done_.push_back(std::move(command));
  if (done_.size() > kMaxSteps) done_.erase(done_.begin());
  sealed_ = false;
  return cursor;
}

bool UndoHistory::Undo(PieceTable& buffer, std::size_t& cursor) {
  if (done_.empty()) return false;
  cursor = done_.back()->Undo(buffer);
  undone_.push_back(std::move(done_.back()));
  done_.pop_back();
  sealed_ = true;
  return true;
}

bool UndoHistory::Redo(PieceTable& buffer, std::size_t& cursor) {
  if (undone_.empty()) return false;
  cursor = undone_.back()->Apply(buffer);
  done_.push_back(std::move(undone_.back()));
  undone_.pop_back();
  sealed_ = true;
  return true;
}

}  // namespace terdoc
