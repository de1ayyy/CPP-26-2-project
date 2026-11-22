// 화면 부분 갱신을 확인함.

#include <string>
#include <vector>

#include "terminal/screen.h"
#include "test_runner.h"

using terdoc::Screen;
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
  Screen screen;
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
