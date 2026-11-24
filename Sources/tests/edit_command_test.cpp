// 편집 명령 객체와 실행 취소 기록을 확인함.

#include <cstddef>
#include <memory>
#include <string>

#include "edit/edit_command.h"
#include "edit/piece_table.h"
#include "test_runner.h"

using terdoc::EraseCommand;
using terdoc::InsertCommand;
using terdoc::PieceTable;
using terdoc::UndoHistory;

namespace {

// 한 글자씩 입력하는 것처럼 명령을 실행함
std::size_t TypeText(UndoHistory& history, PieceTable& buffer,
                     std::size_t cursor, const std::u32string& text) {
  for (char32_t ch : text) {
    cursor = history.Execute(
        std::make_unique<InsertCommand>(cursor, std::u32string(1, ch)),
        buffer);
  }
  return cursor;
}

}  // namespace

TEST(EditCommand, InsertAndEraseCanBeUndone) {
  PieceTable buffer(U"장애 보고서");
  InsertCommand insert(3, U"긴급 ");
  EXPECT_EQ(insert.Apply(buffer), std::size_t{6});
  EXPECT_TRUE(buffer.Text() == U"장애 긴급 보고서");
  EXPECT_EQ(insert.Undo(buffer), std::size_t{3});
  EXPECT_TRUE(buffer.Text() == U"장애 보고서");

  EraseCommand erase(0, U"장애 ", 3);
  EXPECT_EQ(erase.Apply(buffer), std::size_t{0});
  EXPECT_TRUE(buffer.Text() == U"보고서");
  EXPECT_EQ(erase.Undo(buffer), std::size_t{3});  // 지우기 전 커서로 돌아감
  EXPECT_TRUE(buffer.Text() == U"장애 보고서");
}

TEST(EditCommand, UndoesTypingWordByWord) {
  PieceTable buffer;
  UndoHistory history;
  std::size_t cursor = TypeText(history, buffer, 0, U"disk full\nnow");
  // "disk ", "full", 줄바꿈, "now"의 네 단계
  EXPECT_EQ(history.UndoCount(), std::size_t{4});
  EXPECT_TRUE(history.Undo(buffer, cursor));
  EXPECT_TRUE(buffer.Text() == U"disk full\n");
  EXPECT_TRUE(history.Undo(buffer, cursor));
  EXPECT_TRUE(history.Undo(buffer, cursor));
  EXPECT_TRUE(buffer.Text() == U"disk ");
  EXPECT_EQ(cursor, std::size_t{5});
  EXPECT_TRUE(history.Redo(buffer, cursor));
  EXPECT_TRUE(buffer.Text() == U"disk full");
  EXPECT_EQ(cursor, std::size_t{9});
}

TEST(EditCommand, MergesRepeatedBackspaceAndDelete) {
  PieceTable buffer(U"abcdef");
  UndoHistory history;
  // 4번 위치에서 Backspace 두 번 → "abef"
  history.Execute(std::make_unique<EraseCommand>(3, U"d", 4), buffer);
  history.Execute(std::make_unique<EraseCommand>(2, U"c", 3), buffer);
  // 같은 위치에서 Delete 두 번 → "ab"
  history.Seal();
  history.Execute(std::make_unique<EraseCommand>(2, U"e", 2), buffer);
  history.Execute(std::make_unique<EraseCommand>(2, U"f", 2), buffer);
  EXPECT_TRUE(buffer.Text() == U"ab");
  EXPECT_EQ(history.UndoCount(), std::size_t{2});
  std::size_t cursor = 0;
  history.Undo(buffer, cursor);
  EXPECT_TRUE(buffer.Text() == U"abef");
  EXPECT_EQ(cursor, std::size_t{2});
  history.Undo(buffer, cursor);
  EXPECT_TRUE(buffer.Text() == U"abcdef");
  EXPECT_EQ(cursor, std::size_t{4});
}

TEST(EditCommand, NewEditClearsRedo) {
  PieceTable buffer;
  UndoHistory history;
  std::size_t cursor = TypeText(history, buffer, 0, U"ab");
  history.Undo(buffer, cursor);
  EXPECT_EQ(history.RedoCount(), std::size_t{1});
  TypeText(history, buffer, cursor, U"x");
  EXPECT_EQ(history.RedoCount(), std::size_t{0});
  EXPECT_FALSE(history.Redo(buffer, cursor));
}

TEST(EditCommand, KeepsLimitedNumberOfSteps) {
  PieceTable buffer;
  UndoHistory history;
  std::size_t cursor = 0;
  for (std::size_t i = 0; i < UndoHistory::kMaxSteps + 5; ++i) {
    cursor = history.Execute(
        std::make_unique<InsertCommand>(cursor, U"\n"), buffer);
  }
  EXPECT_EQ(history.UndoCount(), UndoHistory::kMaxSteps);
  while (history.Undo(buffer, cursor)) {
  }
  EXPECT_EQ(buffer.Length(), std::size_t{5});  // 가장 오래된 5단계는 남음
}
