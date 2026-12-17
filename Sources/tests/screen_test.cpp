// 화면 부분 갱신을 확인함. 1차(바뀐 줄만)와 2차(글자 단위, 화면 밀기).

#include <random>
#include <string>
#include <vector>

#include "terminal/screen.h"
#include "terminal/virtual_terminal.h"
#include "test_runner.h"

using terdoc::Screen;
using terdoc::VirtualTerminal;
using Lines = std::vector<std::string>;

namespace {

bool Contains(const std::string& text, const std::string& part) {
  return text.find(part) != std::string::npos;
}

}  // namespace

TEST(Screen, FirstRenderDrawsEveryRow) {
  Screen screen;
  const std::string out = screen.Render({"첫 줄", "둘째 줄", "셋째 줄"}, 1, 1);
  EXPECT_EQ(screen.last_redrawn_rows(), 3);
  EXPECT_TRUE(Contains(out, "\x1b[2J"));  // 처음에는 화면을 지우고 그림
  EXPECT_TRUE(Contains(out, "둘째 줄"));
}

TEST(Screen, RedrawsOnlyChangedRows) {
  Screen screen({false, false});  // 1차
  const Lines before = {"장애 보고서", "1. 증상", "웹 서버가 응답하지 않음"};
  const std::string full = screen.Render(before, 3, 1);
  Lines after = before;
  after[1] = "1. 증상 (14:32)";
  const std::string partial = screen.Render(after, 2, 10);
  EXPECT_EQ(screen.last_redrawn_rows(), 1);
  EXPECT_TRUE(Contains(partial, "\x1b[2;1H1. 증상 (14:32)"));
  EXPECT_FALSE(Contains(partial, "장애 보고서"));
  EXPECT_TRUE(partial.size() < full.size());
}

TEST(Screen, SameScreenOnlyMovesCursor) {
  Screen screen;
  const Lines lines = {"a", "b"};
  screen.Render(lines, 1, 1);
  const std::string out = screen.Render(lines, 2, 2);
  EXPECT_EQ(screen.last_redrawn_rows(), 0);
  EXPECT_EQ(out, std::string("\x1b[?25l\x1b[2;2H\x1b[?25h"));
}

TEST(Screen, InvalidateRedrawsEverything) {
  Screen screen;
  const Lines lines = {"a", "b"};
  screen.Render(lines, 1, 1);
  screen.Invalidate();
  screen.Render(lines, 1, 1);
  EXPECT_EQ(screen.last_redrawn_rows(), 2);
  screen.Render({"a", "b", "c"}, 1, 1);  // 줄 수가 바뀌어도 전체를 다시 그림
  EXPECT_EQ(screen.last_redrawn_rows(), 3);
}

TEST(Screen, CharDiffSendsOnlyChangedTail) {
  Screen screen;
  screen.Render({"장애 보고서", "1. 증상"}, 1, 1);
  const std::string out =
      screen.Render({"장애 보고서", "1. 증상 (14:32)"}, 2, 1);
  // "1. 증상"은 7칸이므로 8번째 칸부터 덧붙인 글만 보냄
  EXPECT_TRUE(Contains(out, "\x1b[2;8H (14:32)"));
  EXPECT_FALSE(Contains(out, "증상"));
  EXPECT_FALSE(Contains(out, "\x1b[K"));  // 줄이 길어졌으면 지우지 않음
}

TEST(Screen, CharDiffTurnsAttributeBackOn) {
  Screen screen;
  screen.Render({"\x1b[7m 저장 | 1줄 3칸 \x1b[0m"}, 1, 1);
  const std::string out =
      screen.Render({"\x1b[7m 저장 | 1줄 4칸 \x1b[0m"}, 1, 1);
  // 반전 속성 안에서 바뀐 숫자 하나만 속성을 다시 켜고 보냄
  EXPECT_TRUE(Contains(out, "\x1b[7m4\x1b[0m"));
  EXPECT_FALSE(Contains(out, "저장"));
}

TEST(Screen, InsertsAndDeletesCellsInsideLine) {
  Screen screen;
  screen.Render({"가나다라마바"}, 1, 1);
  // 가운데에 글자가 들어가면 칸을 끼워 넣고(ICH) 그 글자만 씀
  std::string out = screen.Render({"가나X다라마바"}, 1, 1);
  EXPECT_TRUE(Contains(out, "\x1b[1;5H\x1b[1@X"));
  EXPECT_FALSE(Contains(out, "다라"));
  // 다시 빠지면 칸을 지움(DCH)
  out = screen.Render({"가나다라마바"}, 1, 1);
  EXPECT_TRUE(Contains(out, "\x1b[1;5H\x1b[1P"));
}

TEST(Screen, ClearsLineOnlyWhenItGetsShorter) {
  Screen screen;
  screen.Render({"abcdef"}, 1, 1);
  EXPECT_TRUE(Contains(screen.Render({"abc"}, 1, 1), "\x1b[1;4H\x1b[K"));
  EXPECT_FALSE(Contains(screen.Render({"abcxyz"}, 1, 1), "\x1b[K"));
}

TEST(Screen, GuessScrollsFindsMovedRows) {
  const Lines before = {"a", "b", "c", "d", "e", "상태"};
  const std::vector<terdoc::ScrollPlan> up =
      terdoc::GuessScrolls(before, {"b", "c", "d", "e", "f", "상태"});
  EXPECT_EQ(up.size(), std::size_t(1));
  EXPECT_EQ(up[0].count, 1);
  EXPECT_EQ(up[0].matched, 4);
  EXPECT_EQ(up[0].top, 0);
  EXPECT_EQ(up[0].bottom, 4);  // 상태 표시줄은 영역에 넣지 않음
  const std::vector<terdoc::ScrollPlan> down =
      terdoc::GuessScrolls(before, {"a", "b", "새 줄", "c", "d", "상태"});
  EXPECT_EQ(down.size(), std::size_t(1));
  EXPECT_EQ(down[0].count, -1);
  EXPECT_EQ(down[0].top, 2);
  EXPECT_EQ(down[0].bottom, 4);
  EXPECT_TRUE(terdoc::GuessScrolls(before, before).empty());
}

TEST(Screen, ScrollsRegionInsteadOfRedrawingRows) {
  const Lines before = {"첫째 줄", "둘째 줄", "셋째 줄", "넷째 줄", "상태"};
  Screen screen;
  screen.Render(before, 1, 1);
  // 한 줄 아래로 넘기면 1~4줄 영역을 위로 밀고 새 줄 하나만 그림
  const Lines next = {"둘째 줄", "셋째 줄", "넷째 줄", "다섯째 줄", "상태"};
  std::string out = screen.Render(next, 4, 1);
  EXPECT_TRUE(Contains(out, "\x1b[1;4r\x1b[S\x1b[r"));
  EXPECT_EQ(screen.last_scrolled_rows(), 1);
  EXPECT_EQ(screen.last_redrawn_rows(), 1);
  EXPECT_FALSE(Contains(out, "셋째"));
  // 되돌아가면 아래로 밂
  out = screen.Render(before, 1, 1);
  EXPECT_TRUE(Contains(out, "\x1b[1;4r\x1b[T\x1b[r"));
  EXPECT_EQ(screen.last_scrolled_rows(), -1);
  // 1차는 밀지 않고 네 줄을 다시 씀
  Screen first({false, false});
  first.Render(before, 1, 1);
  first.Render(next, 4, 1);
  EXPECT_EQ(first.last_redrawn_rows(), 4);
  EXPECT_EQ(first.last_scrolled_rows(), 0);
}

namespace {

// 화면 폭 20칸에 맞는 줄을 무작위로 만듦. 한글, 영문, 속성, 꽉 찬 줄을 섞음.
std::string RandomLine(std::mt19937& random) {
  struct Token {
    const char* text;
    int width;
  };
  const Token tokens[] = {{"가", 2},
                          {"나다", 4},
                          {"ab", 2},
                          {"c", 1},
                          {" ", 1},
                          {"\x1b[1m굵게\x1b[22m", 4},
                          {"\x1b[4m밑\x1b[24m", 2},
                          {"\x1b[2m-\x1b[22m", 1}};
  if (random() % 8 == 0) {  // 화면 끝 칸까지 찬 반전 줄 (상태 표시줄 모양)
    std::string bar = "\x1b[7m";
    for (int i = 0; i < 10; ++i) bar += random() % 2 == 0 ? "줄" : "ab";
    return bar + "\x1b[0m";
  }
  std::string line;
  int width = 0;
  const int length = static_cast<int>(random() % 8);
  for (int i = 0; i < length; ++i) {
    const Token& token = tokens[random() % 8];
    if (width + token.width > 20) break;
    line += token.text;
    width += token.width;
  }
  return line;
}

}  // namespace

TEST(Screen, RandomEditsDrawSameScreenAsFullRedraw) {
  // 줄 바꾸기, 줄 넣기(아래로 밀림), 줄 빼기(위로 밀림)를 무작위로 500번 하며
  // 2차 출력을 가상 터미널에 넣은 화면이 줄들을 그대로 그린 화면과 같은지 봄
  const int rows = 8;
  const int cols = 20;
  std::mt19937 random(2026);
  Lines lines;
  for (int i = 0; i < rows; ++i) lines.push_back(RandomLine(random));
  Screen second;
  Screen char_only({true, false});
  VirtualTerminal second_view(rows, cols);
  VirtualTerminal char_view(rows, cols);
  int differences = 0;
  int scrolled = 0;
  for (int step = 0; step < 500; ++step) {
    const int row = static_cast<int>(random() % (rows - 1));
    switch (random() % 3) {
      case 0:
        lines[row] = RandomLine(random);
        break;
      case 1:  // row 자리에 줄을 넣어 아래 줄들이 밀림 (상태 줄은 그대로)
        lines.insert(lines.begin() + row, RandomLine(random));
        lines.erase(lines.end() - 2);
        break;
      default:  // row 줄을 빼서 아래 줄들이 올라옴
        lines.erase(lines.begin() + row);
        lines.insert(lines.end() - 1, RandomLine(random));
    }
    second_view.Feed(second.Render(lines, 1, 1));
    char_view.Feed(char_only.Render(lines, 1, 1));
    if (second.last_scrolled_rows() != 0) ++scrolled;
    const VirtualTerminal expected =
        VirtualTerminal::Painted(rows, cols, lines);
    if (!second_view.SameScreen(expected)) ++differences;
    if (!char_view.SameScreen(expected)) ++differences;
  }
  EXPECT_EQ(differences, 0);
  EXPECT_TRUE(scrolled > 0);  // 화면 밀기도 실제로 썼음
  EXPECT_EQ(second_view.unknown(), 0);
}
