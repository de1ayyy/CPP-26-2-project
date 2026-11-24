// 커서 이동 계산(줄, 화면 칸, 단어)을 확인함.

#include <cstddef>
#include <string>

#include "edit/cursor_motion.h"
#include "test_runner.h"

using terdoc::ColumnOf;
using terdoc::LineEnd;
using terdoc::LineStart;
using terdoc::MoveLines;
using terdoc::NextWord;
using terdoc::PositionAtColumn;
using terdoc::PreviousWord;

TEST(CursorMotion, FindsLineStartAndEnd) {
  const std::u32string text = U"ab\ncde\n";
  EXPECT_EQ(LineStart(text, 5), std::size_t{3});
  EXPECT_EQ(LineEnd(text, 4), std::size_t{6});
  EXPECT_EQ(LineStart(text, 7), std::size_t{7});  // 마지막 빈 줄
  EXPECT_EQ(LineEnd(text, 7), std::size_t{7});
}

TEST(CursorMotion, CountsColumnsByDisplayWidth) {
  const std::u32string text = U"x\n장애a";
  EXPECT_EQ(ColumnOf(text, 2), 0);
  EXPECT_EQ(ColumnOf(text, 4), 4);  // 한글 두 글자는 4칸
  EXPECT_EQ(ColumnOf(text, 5), 5);
  EXPECT_EQ(PositionAtColumn(text, 2, 4), std::size_t{4});
  EXPECT_EQ(PositionAtColumn(text, 2, 3), std::size_t{3});  // '애'의 가운데
  EXPECT_EQ(PositionAtColumn(text, 2, 99), std::size_t{5});  // 줄 끝
}

TEST(CursorMotion, KeepsScreenColumnAcrossLines) {
  // 영문 줄의 4번째 칸에서 위로 올라가면 한글 줄에서도 같은 칸(두 글자 뒤)에 감
  const std::u32string text = U"장애보고\nweb-01";
  EXPECT_EQ(MoveLines(text, 9, -1, ColumnOf(text, 9)), std::size_t{2});
  EXPECT_EQ(MoveLines(text, 2, 1, ColumnOf(text, 2)), std::size_t{9});
  EXPECT_EQ(MoveLines(text, 2, 5, 99), text.size());  // 마지막 줄에서 멈춤
  EXPECT_EQ(MoveLines(text, 9, -5, 0), std::size_t{0});
}

TEST(CursorMotion, MovesByWord) {
  const std::u32string text = U"장애 발생  web-01\n원인";
  EXPECT_EQ(NextWord(text, 0), std::size_t{3});
  EXPECT_EQ(NextWord(text, 3), std::size_t{7});
  EXPECT_EQ(NextWord(text, 7), std::size_t{13});  // 줄 끝에서 멈춤
  EXPECT_EQ(NextWord(text, 13), std::size_t{14});  // 줄바꿈을 넘어감
  EXPECT_EQ(NextWord(text, text.size()), text.size());
  EXPECT_EQ(PreviousWord(text, 14), std::size_t{13});
  EXPECT_EQ(PreviousWord(text, 13), std::size_t{7});
  EXPECT_EQ(PreviousWord(text, 7), std::size_t{3});
  EXPECT_EQ(PreviousWord(text, 4), std::size_t{3});  // 단어 가운데 → 그 단어 처음
  EXPECT_EQ(PreviousWord(text, 3), std::size_t{0});
  EXPECT_EQ(PreviousWord(text, 0), std::size_t{0});
}
