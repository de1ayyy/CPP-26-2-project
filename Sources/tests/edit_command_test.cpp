// 편집 명령 객체와 실행 취소 기록을 확인함.

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

#include "edit/edit_command.h"
#include "edit/piece_table.h"
#include "test_runner.h"

using terdoc::EraseCommand;
using terdoc::InsertCommand;
using terdoc::PieceTable;
using terdoc::ReplaceCommand;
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

TEST(EditCommand, ReplacesManyPlacesAsOneStep) {
  PieceTable buffer(U"disk full, disk slow, disk");
  UndoHistory history;
  // 짧은 글을 긴 글로: 뒤쪽 위치가 밀려도 맞게 바꿈
  std::size_t cursor = history.Execute(
      std::make_unique<ReplaceCommand>(std::vector<std::size_t>{0, 11, 22},
                                       U"disk", U"디스크 장치"),
      buffer);
  EXPECT_TRUE(buffer.Text() == U"디스크 장치 full, 디스크 장치 slow, 디스크 장치");
  EXPECT_EQ(cursor, buffer.Length());  // 마지막으로 바꾼 글 뒤
  EXPECT_EQ(history.UndoCount(), std::size_t{1});
  EXPECT_TRUE(history.Undo(buffer, cursor));
  EXPECT_TRUE(buffer.Text() == U"disk full, disk slow, disk");
  EXPECT_EQ(cursor, std::size_t{0});
  EXPECT_TRUE(history.Redo(buffer, cursor));
  EXPECT_TRUE(buffer.Text() == U"디스크 장치 full, 디스크 장치 slow, 디스크 장치");
}

TEST(EditCommand, ReplacesWithShorterOrEmptyText) {
  PieceTable buffer(U"장애-장애-끝");
  ReplaceCommand shorter({0, 3}, U"장애", U"X");
  EXPECT_EQ(shorter.Apply(buffer), std::size_t{3});  // "X-X" 뒤
  EXPECT_TRUE(buffer.Text() == U"X-X-끝");
  EXPECT_EQ(shorter.Undo(buffer), std::size_t{0});
  EXPECT_TRUE(buffer.Text() == U"장애-장애-끝");

  ReplaceCommand erase({0, 3}, U"장애", U"");  // 바꿀 글이 비면 지우기
  EXPECT_EQ(erase.Apply(buffer), std::size_t{1});
  EXPECT_TRUE(buffer.Text() == U"--끝");
  erase.Undo(buffer);
  EXPECT_TRUE(buffer.Text() == U"장애-장애-끝");
}
