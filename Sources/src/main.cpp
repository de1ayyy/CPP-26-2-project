// 터독터독(ter.doc) 프로그램의 시작점.
//
//   terdoc [문서.tdoc]  문서를 열어 편집함 (없으면 새로 만듦)
//   terdoc --keys      키 확인 모드: 누른 키와 글자의 화면 폭을 보여 줌 (Ctrl+Q로 종료)
//   terdoc --version   버전을 출력함

#include <cstdio>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "edit/editor.h"
#include "terminal/key.h"
#include "terminal/screen.h"
#include "terminal/terminal.h"
#include "text/utf8.h"

#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#endif

namespace {

constexpr char kVersion[] = "0.2.0";
constexpr char kDefaultFile[] = "새문서.tdoc";
constexpr int kMaxHistory = 15;  // 키 확인 모드에서 보여 줄 최근 키 수

void PrintUsage() {
  std::cout << "터독터독(ter.doc) " << kVersion << "\n"
            << "사용법:\n"
            << "  terdoc [문서.tdoc]  문서를 열어 편집함 (없으면 새로 만듦)\n"
            << "  terdoc --keys      키 확인 모드 (Ctrl+Q로 종료)\n"
            << "  terdoc --version   버전 출력\n"
            << "편집 키: Ctrl+S 저장, Ctrl+F 찾기, Ctrl+R 바꾸기, "
               "Ctrl+K 한/영 전환, Ctrl+Q 끝내기\n";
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

// 문서 편집 화면을 실행함. 키를 누를 때마다 바뀐 줄만 다시 그림.
int RunEditor(const std::string& path) {
  terdoc::Editor editor(path);
  std::string error;
  if (!editor.Open(error)) {
    std::cerr << error << "\n";
    return 1;
  }
  std::unique_ptr<terdoc::Terminal> terminal = terdoc::CreateTerminal();
  if (!terminal) {
    std::cerr << "터미널에서 실행해야 합니다.\n";
    return 1;
  }
  terdoc::Screen screen;
  terdoc::ScreenSize size = terminal->Size();
  auto draw = [&]() {
    const terdoc::Editor::View view = editor.Draw(size);
    terminal->Write(
        screen.Render(view.lines, view.cursor_row, view.cursor_col));
    terminal->Flush();
  };
  draw();
  while (true) {
    terdoc::Key key;
    if (!terminal->ReadKey(key, 200)) {
      // 입력이 없으면 창 크기가 바뀐 경우에만 전체를 다시 그림
      const terdoc::ScreenSize now = terminal->Size();
      if (now.rows != size.rows || now.cols != size.cols) {
        size = now;
        screen.Invalidate();
        draw();
      }
      continue;
    }
    if (!editor.HandleKey(key)) break;
    draw();
  }
  return 0;
}

// 실행 인자를 UTF-8 문자열로 가져옴. Windows는 한글 파일 이름이 깨지지 않도록
// UTF-16 명령줄을 읽어서 바꿈.
std::vector<std::string> Arguments(int argc, char* argv[]) {
  std::vector<std::string> args;
#ifdef _WIN32
  int count = 0;
  wchar_t** wide = CommandLineToArgvW(GetCommandLineW(), &count);
  if (wide != nullptr) {
    for (int i = 0; i < count; ++i) {
      const int size = WideCharToMultiByte(CP_UTF8, 0, wide[i], -1, nullptr, 0,
                                           nullptr, nullptr);
      std::string arg(static_cast<std::size_t>(size > 0 ? size - 1 : 0), '\0');
      WideCharToMultiByte(CP_UTF8, 0, wide[i], -1, &arg[0], size, nullptr,
                          nullptr);
      args.push_back(arg);
    }
    LocalFree(wide);
    return args;
  }
#endif
  for (int i = 0; i < argc; ++i) args.push_back(argv[i]);
  return args;
}

#ifdef _WIN32
// 실행하는 동안 콘솔 출력을 UTF-8로 바꾸고, 끝나면 원래대로 되돌림
class ConsoleUtf8 {
 public:
  ConsoleUtf8() : original_(GetConsoleOutputCP()) {
    SetConsoleOutputCP(CP_UTF8);
  }
  ~ConsoleUtf8() { SetConsoleOutputCP(original_); }

 private:
  UINT original_;
};
#endif

}  // namespace

int main(int argc, char* argv[]) {
#ifdef _WIN32
  const ConsoleUtf8 console;
#endif
  const std::vector<std::string> args = Arguments(argc, argv);
  if (args.size() < 2) return RunEditor(kDefaultFile);
  const std::string& option = args[1];
  if (option == "--version") {
    std::cout << "terdoc " << kVersion << "\n";
    return 0;
  }
  if (option == "--keys") return RunKeyViewer();
  if (option == "--help" || option == "-h") {
    PrintUsage();
    return 0;
  }
  if (!option.empty() && option[0] == '-') {
    PrintUsage();
    return 1;
  }
  return RunEditor(option);
}
