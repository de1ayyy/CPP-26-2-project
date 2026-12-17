// 부분 갱신 검사에 쓰는 가상 터미널을 확인함.

#include <string>

#include "terminal/virtual_terminal.h"
#include "test_runner.h"

using terdoc::VirtualTerminal;

TEST(VirtualTerminal, WritesWideCharsAndAttributes) {
  VirtualTerminal screen(2, 6);
  screen.Feed("\x1b[1;1H가\x1b[7mb\x1b[0mc");
  EXPECT_EQ(screen.Row(1), std::string("가[8|b]c  "));
  EXPECT_EQ(screen.cursor_col(), 5);
  // 폭 2칸 글자의 뒤 반쪽을 덮으면 앞 반쪽도 지워짐
  screen.Feed("\x1b[1;2Hx");
  EXPECT_EQ(screen.Row(1), std::string(" x[8|b]c  "));
}

TEST(VirtualTerminal, KeepsCursorInLastColumnUntilNextChar) {
  VirtualTerminal screen(2, 5);
  screen.Feed("\x1b[1;1Habcde");
  EXPECT_EQ(screen.cursor_col(), 5);  // 마지막 칸에 머묾
  screen.Feed("\x1b[K");             // 마지막 칸부터 지우므로 e가 지워짐
  EXPECT_EQ(screen.Row(1), std::string("abcd "));
  screen.Feed("\x1b[1;1Habcdef");    // 다음 글자에서 줄을 넘김
  EXPECT_EQ(screen.Row(2), std::string("f    "));
}

TEST(VirtualTerminal, ScrollsOnlyInsideRegion) {
  VirtualTerminal screen(4, 3);
  screen.Feed("\x1b[1;1Ha\x1b[2;1Hb\x1b[3;1Hc\x1b[4;1Hd");
  screen.Feed("\x1b[2;3r\x1b[S\x1b[r");  // 2~3줄만 위로 밂
  EXPECT_EQ(screen.Row(1), std::string("a  "));
  EXPECT_EQ(screen.Row(2), std::string("c  "));
  EXPECT_EQ(screen.Row(3), std::string("   "));
  EXPECT_EQ(screen.Row(4), std::string("d  "));
  screen.Feed("\x1b[1;3r\x1b[2T\x1b[r");  // 1~3줄을 아래로 두 줄 밂
  EXPECT_EQ(screen.Row(1), std::string("   "));
  EXPECT_EQ(screen.Row(3), std::string("a  "));
  EXPECT_EQ(screen.unknown(), 0);
}

TEST(VirtualTerminal, InsertsAndDeletesCells) {
  VirtualTerminal screen(1, 6);
  screen.Feed("\x1b[1;1Habcd");
  screen.Feed("\x1b[1;2H\x1b[2@");  // b 앞에 빈칸 2개
  EXPECT_EQ(screen.Row(1), std::string("a  bcd"));
  screen.Feed("\x1b[1;2H\x1b[2P");  // 다시 2칸 지움
  EXPECT_EQ(screen.Row(1), std::string("abcd  "));
  // 밀려서 끝 칸에 앞 반쪽만 남은 한글은 지워짐
  screen.Feed("\x1b[1;1H\x1b[K가나다\x1b[1;1H\x1b[1@");
  EXPECT_EQ(screen.Row(1), std::string(" 가나 "));
  EXPECT_TRUE(VirtualTerminal::Painted(1, 6, {" 가나"}).SameScreen(screen));
}

TEST(VirtualTerminal, HandlesLineControlsAndCountsUnknown) {
  VirtualTerminal screen(3, 4);
  // ?로 시작하는 설정(커서 숨기기)은 무시함. \r은 줄 앞으로, \n은 칸은 그대로 다음 줄
  screen.Feed("\x1b[?25l\x1b[1;1Hab\rc\nd");
  EXPECT_EQ(screen.Row(1), std::string("cb  "));
  EXPECT_EQ(screen.Row(2), std::string(" d  "));
  // 폭이 0인 결합 문자는 앞 글자에 붙음 (e + ́ = é)
  screen.Feed("\x1b[3;1He\xcc\x81");
  EXPECT_EQ(screen.Row(3), std::string("e\xcc\x81   "));
  EXPECT_EQ(screen.unknown(), 0);
  // 편집기가 쓰지 않는 제어(ESC M, 줄 앞 지우기, 아래 지우기, 글자색)는 셈
  screen.Feed("\x1bM\x1b[1K\x1b[0J\x1b[31m");
  EXPECT_EQ(screen.unknown(), 4);
  // 화면 전체 지우기
  screen.Feed("\x1b[2J");
  EXPECT_EQ(screen.Row(1), std::string("    "));
  EXPECT_EQ(screen.Row(3), std::string("    "));
  // 끝나지 않은 시퀀스도 셈
  screen.Feed("\x1b[1");
  EXPECT_EQ(screen.unknown(), 5);
  // 화면 밖 위치는 마지막 줄·칸으로 맞춤
  screen.Feed("\x1b[9;9Hz");
  EXPECT_EQ(screen.Row(3), std::string("   z"));
}
