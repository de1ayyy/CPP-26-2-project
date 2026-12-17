// 운영체제와 상관없는 터미널 공통 부분(키 읽기, 출력 모으기, SGR 속성)을 확인함.
// 실제 터미널 대신 미리 정한 바이트를 돌려주는 가짜 터미널을 씀.

#include <deque>
#include <string>
#include <utility>
#include <vector>

#include "terminal/terminal.h"
#include "test_runner.h"

using terdoc::Key;
using terdoc::KeyType;

namespace {

// ReadBytes가 부를 때마다 chunks를 하나씩 돌려줌. 빈 문자열은 시간 초과로 봄.
class FakeTerminal : public terdoc::Terminal {
 public:
  explicit FakeTerminal(std::deque<std::string> chunks)
      : chunks_(std::move(chunks)) {}

  terdoc::ScreenSize Size() const override { return {24, 80}; }

  std::vector<int> waits;   // ReadBytes가 받은 기다리는 시간
  std::vector<std::string> writes;  // WriteBytes로 나간 출력

 protected:
  bool ReadBytes(std::string& bytes, int timeout_ms) override {
    waits.push_back(timeout_ms);
    if (chunks_.empty()) return false;
    const std::string chunk = chunks_.front();
    chunks_.pop_front();
    if (chunk.empty()) return false;
    bytes += chunk;
    return true;
  }
  void WriteBytes(const std::string& bytes) override {
    writes.push_back(bytes);
  }

 private:
  std::deque<std::string> chunks_;
};

}  // namespace

TEST(Terminal, ReadKeyJoinsBytesFromSeveralReads) {
  // ↑ 시퀀스가 두 번에 나뉘어 오고, 한 번에 키 두 개가 옴
  FakeTerminal terminal({"\x1b[", "Aab"});
  Key key;
  EXPECT_TRUE(terminal.ReadKey(key, 1000));
  EXPECT_EQ(key, Key::Of(KeyType::kUp));
  // ESC를 받은 뒤에는 나머지 바이트를 짧게(30ms) 기다림
  EXPECT_EQ(terminal.waits, (std::vector<int>{1000, 30}));
  EXPECT_TRUE(terminal.ReadKey(key, 1000));
  EXPECT_EQ(key, Key::Char(U'a'));
  // 이미 받아 둔 키는 다시 읽지 않고 돌려줌
  EXPECT_TRUE(terminal.ReadKey(key, 1000));
  EXPECT_EQ(key, Key::Char(U'b'));
  EXPECT_EQ(terminal.waits.size(), std::size_t(2));
  // 더 들어온 것이 없으면 false
  EXPECT_FALSE(terminal.ReadKey(key, 1000));
}

TEST(Terminal, LoneEscapeBecomesEscapeAfterWaiting) {
  // ESC 뒤 30ms 안에 아무것도 오지 않으면 Esc 키로 봄
  FakeTerminal terminal({"\x1b", ""});
  Key key;
  EXPECT_TRUE(terminal.ReadKey(key, 1000));
  EXPECT_EQ(key, Key::Of(KeyType::kEscape));
  EXPECT_EQ(terminal.waits, (std::vector<int>{1000, 30}));
}

TEST(Terminal, FlushWritesCollectedOutputOnce) {
  FakeTerminal terminal({});
  terminal.Flush();  // 모은 것이 없으면 쓰지 않음
  EXPECT_TRUE(terminal.writes.empty());
  terminal.Write("\x1b[H");
  terminal.Write("터독");
  terminal.Flush();
  terminal.Flush();
  EXPECT_EQ(terminal.writes, (std::vector<std::string>{"\x1b[H터독"}));
}

TEST(Terminal, AppliesAndWritesSgrAttributes) {
  using terdoc::ansi::ApplySgr;
  using terdoc::ansi::kBold;
  using terdoc::ansi::kDim;
  using terdoc::ansi::kReverse;
  using terdoc::ansi::kUnderline;
  using terdoc::ansi::Sgr;
  int attr = 0;
  EXPECT_TRUE(ApplySgr("1;4;7", attr));
  EXPECT_EQ(attr, kBold | kUnderline | kReverse);
  EXPECT_EQ(Sgr(attr), std::string("\x1b[1;4;7m"));
  // 22는 굵게와 흐리게를, 24는 밑줄을, 27은 반전을 끔
  EXPECT_TRUE(ApplySgr("2;22", attr));
  EXPECT_EQ(attr, kUnderline | kReverse);
  EXPECT_TRUE(ApplySgr("24;27", attr));
  EXPECT_EQ(attr, 0);
  EXPECT_EQ(Sgr(attr), std::string(""));
  // 빈 값과 0은 모두 지움
  attr = terdoc::ansi::kDim;
  EXPECT_TRUE(ApplySgr("", attr));
  EXPECT_EQ(attr, 0);
  attr = terdoc::ansi::kBold;
  EXPECT_TRUE(ApplySgr("0", attr));
  EXPECT_EQ(attr, 0);
  // 쓰지 않는 속성(글자색 31)은 모르는 것으로 알림
  EXPECT_FALSE(ApplySgr("31", attr));
  EXPECT_EQ(terdoc::ansi::MoveTo(3, 10), std::string("\x1b[3;10H"));
}
