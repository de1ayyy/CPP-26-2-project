// 터독터독(ter.doc) 프로그램의 시작점.
//
//   terdoc --version   버전을 출력함
//   terdoc --keys      키 확인 모드: 누른 키와 글자의 화면 폭을 보여 줌 (Ctrl+Q로 종료)

#include <cstdio>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "terminal/key.h"
#include "terminal/terminal.h"
#include "text/utf8.h"

namespace {

constexpr char kVersion[] = "0.1.0";
constexpr int kMaxHistory = 15;  // 키 확인 모드에서 보여 줄 최근 키 수

void PrintUsage() {
  std::cout << "터독터독(ter.doc) " << kVersion << "\n"
            << "사용법:\n"
            << "  terdoc --version   버전 출력\n"
            << "  terdoc --keys      키 확인 모드 (Ctrl+Q로 종료)\n";
}

// 누른 키를 한 줄로 설명함. 글자는 코드 포인트와 화면 폭도 함께 보여 줌.
std::string DescribeKey(const terdoc::Key& key) {
  std::ostringstream line;
  line << key;
  if (key.type == terdoc::KeyType::kChar) {
    char code[16];
    std::snprintf(code, sizeof(code), "U+%04X", static_cast<unsigned>(key.ch));
    line << "  " << code << "  폭 " << terdoc::DisplayWidth(key.ch) << "칸";
  }
  return line.str();
}

void DrawKeyViewer(terdoc::Terminal& terminal,
                   const std::vector<std::string>& history) {
  using namespace terdoc::ansi;
  const terdoc::ScreenSize size = terminal.Size();
  terminal.Write(std::string(HideCursor()) + ClearScreen());
  terminal.Write(MoveTo(1, 1) + Reverse() + " 터독터독 키 확인 모드 " + Reset() +
                 "  화면 " + std::to_string(size.cols) + "x" +
                 std::to_string(size.rows));
  terminal.Write(MoveTo(2, 1) + "키를 누르면 아래에 표시됨. Ctrl+Q로 종료.");
  int row = 4;
  for (const std::string& line : history) {
    terminal.Write(MoveTo(row++, 3) + line + ClearLine());
  }
  terminal.Flush();
}

int RunKeyViewer() {
  std::unique_ptr<terdoc::Terminal> terminal = terdoc::CreateTerminal();
  if (!terminal) {
    std::cerr << "터미널에서 실행해야 합니다.\n";
    return 1;
  }
  std::vector<std::string> history;
  terdoc::ScreenSize drawn_size = terminal->Size();
  DrawKeyViewer(*terminal, history);
  while (true) {
    terdoc::Key key;
    if (!terminal->ReadKey(key, 200)) {
      // 입력이 없으면 창 크기가 바뀐 경우에만 다시 그림
      const terdoc::ScreenSize size = terminal->Size();
      if (size.rows != drawn_size.rows || size.cols != drawn_size.cols) {
        drawn_size = size;
        DrawKeyViewer(*terminal, history);
      }
      continue;
    }
    if (key == terdoc::Key::Ctrl('Q')) break;
    history.push_back(DescribeKey(key));
    if (static_cast<int>(history.size()) > kMaxHistory) {
      history.erase(history.begin());
    }
    DrawKeyViewer(*terminal, history);
  }
  return 0;
}

}  // namespace

int main(int argc, char* argv[]) {
  if (argc < 2) {
    PrintUsage();
    return 0;
  }
  const std::string option = argv[1];
  if (option == "--version") {
    std::cout << "terdoc " << kVersion << "\n";
    return 0;
  }
  if (option == "--keys") return RunKeyViewer();
  PrintUsage();
  return 1;
}
