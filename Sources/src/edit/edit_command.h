// 실행 취소와 다시 실행을 위한 편집 명령 객체.
// 문서를 바꾸는 일(글 넣기, 지우기)을 객체로 만들어 기록해 두고,
// 같은 객체로 되돌리거나(Undo) 다시 적용함(Apply).
// 명령 종류마다 EditCommand를 상속해 가상 함수를 재정의(override)함.

#ifndef TERDOC_EDIT_EDIT_COMMAND_H_
#define TERDOC_EDIT_EDIT_COMMAND_H_

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

#include "edit/piece_table.h"

namespace terdoc {

class EditCommand {
 public:
  virtual ~EditCommand() = default;

  // 문서에 명령을 적용하고, 적용한 뒤의 커서 위치를 반환함
  virtual std::size_t Apply(PieceTable& buffer) const = 0;
  // 적용하기 전으로 되돌리고, 되돌린 뒤의 커서 위치를 반환함
  virtual std::size_t Undo(PieceTable& buffer) const = 0;
  // 바로 뒤에 한 명령(next)을 이 명령에 합칠 수 있으면 합치고 true를 반환함.
  // 이어서 입력한 글자들을 한 번에 되돌리기 위함.
  virtual bool Merge(const EditCommand& next) = 0;
};

// position에 text를 넣는 명령
class InsertCommand : public EditCommand {
 public:
  InsertCommand(std::size_t position, std::u32string text);

  std::size_t Apply(PieceTable& buffer) const override;
  std::size_t Undo(PieceTable& buffer) const override;
  bool Merge(const EditCommand& next) override;

 private:
  std::size_t position_;
  std::u32string text_;
};

// position부터 text 길이만큼 지우는 명령. 되돌릴 때 쓰려고 지운 글을 보관함.
class EraseCommand : public EditCommand {
 public:
  // cursor는 지우기 전 커서 위치 (Backspace면 지운 글 뒤, Delete면 앞)
  EraseCommand(std::size_t position, std::u32string text, std::size_t cursor);

  std::size_t Apply(PieceTable& buffer) const override;
  std::size_t Undo(PieceTable& buffer) const override;
  bool Merge(const EditCommand& next) override;

 private:
  std::size_t position_;
  std::u32string text_;
  std::size_t cursor_;
};

// 같은 글(from)이 있는 여러 위치를 다른 글(to)로 바꾸는 명령.
// 하나만 바꾸기와 모두 바꾸기에 함께 쓰며, 몇 곳을 바꿔도 한 단계로 되돌림.
class ReplaceCommand : public EditCommand {
 public:
  // positions는 바꾸기 전 문서에서 from이 시작하는 위치.
  // 작은 것부터 차례로 두고 서로 겹치지 않아야 함.
  ReplaceCommand(std::vector<std::size_t> positions, std::u32string from,
                 std::u32string to);

  // 커서는 마지막으로 바꾼 글 바로 뒤로 감
  std::size_t Apply(PieceTable& buffer) const override;
  // 커서는 처음 바꾼 자리로 감
  std::size_t Undo(PieceTable& buffer) const override;
  bool Merge(const EditCommand& next) override;

  std::size_t count() const { return positions_.size(); }

 private:
  std::vector<std::size_t> positions_;
  std::u32string from_;
  std::u32string to_;
};

// 실행한 명령과 되돌린 명령을 쌓아 두는 기록
class UndoHistory {
 public:
  static constexpr std::size_t kMaxSteps = 1000;  // 기억하는 최대 단계 수

  // 명령을 적용하고 기록함. 새 명령을 하면 다시 실행할 기록은 지움.
  // 적용한 뒤의 커서 위치를 반환함.
  std::size_t Execute(std::unique_ptr<EditCommand> command, PieceTable& buffer);
  // 마지막 명령을 되돌림. 되돌릴 것이 없으면 false
  bool Undo(PieceTable& buffer, std::size_t& cursor);
  // 마지막으로 되돌린 명령을 다시 적용함. 없으면 false
  bool Redo(PieceTable& buffer, std::size_t& cursor);
  // 다음 명령을 앞 명령에 합치지 않게 끊음 (커서를 옮겼을 때 등)
  void Seal() { sealed_ = true; }

  std::size_t UndoCount() const { return done_.size(); }
  std::size_t RedoCount() const { return undone_.size(); }

 private:
  std::vector<std::unique_ptr<EditCommand>> done_;
  std::vector<std::unique_ptr<EditCommand>> undone_;
  bool sealed_ = true;
};

}  // namespace terdoc

#endif  // TERDOC_EDIT_EDIT_COMMAND_H_
