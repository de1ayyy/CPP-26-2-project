// 터독터독(ter.doc) 프로그램의 시작점.
//
//   terdoc [문서.tdoc]  문서를 열어 편집함 (없으면 새로 만듦)
//   terdoc --keys      키 확인 모드: 누른 키와 글자의 화면 폭을 보여 줌 (Ctrl+Q로 종료)
//   terdoc --version   버전을 출력함
//   terdoc --verify    문서 버전의 해시 체인 검사
//   terdoc --export    문서를 TXT나 HTML로 내보냄
//   terdoc --redraw-eval  화면 부분 갱신의 전송량 측정
//   terdoc --perf-eval    편집 성능과 메모리 측정
//   terdoc --search, --search-eval, --train, --classify, --logs, --log-eval,
//   --draft, --draft-eval
//                      AI 도우미 (비슷한 장애 찾기, 장애 유형 분류)

#include <cstdio>
#include <filesystem>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "ai/ai_commands.h"
#include "edit/editor.h"
#include "edit/perf_eval.h"
#include "edit/redraw_eval.h"
#include "edit/text_export.h"
#include "file/version_store.h"
#include "terminal/key.h"
#include "terminal/screen.h"
#include "terminal/terminal.h"
#include "text/utf8.h"

#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#endif

namespace {

constexpr char kVersion[] = "0.4.0";
constexpr char kDefaultFile[] = "새문서.tdoc";
// 상태 표시줄의 장애 유형에 쓰는 모델. --train으로 지금 폴더에 저장한 파일
constexpr char kModelFile[] = "model.bin";
constexpr int kMaxHistory = 15;  // 키 확인 모드에서 보여 줄 최근 키 수

void PrintUsage() {
  std::cout
      << "터독터독(ter.doc) " << kVersion << "\n"
      << "사용법:\n"
      << "  terdoc [문서.tdoc]   문서를 열어 편집함 (없으면 새로 만듦)\n"
      << "  terdoc --keys       키 확인 모드 (Ctrl+Q로 종료)\n"
      << "  terdoc --version    버전 출력\n"
      << "  terdoc --verify <문서.tdoc>\n"
      << "                      Ctrl+S로 남긴 버전의 해시 체인 검사\n"
      << "                      (바뀐 버전이 있으면 처음 바뀐 번호를 보여 줌)\n"
      << "  terdoc --export <문서.tdoc> <출력 파일.txt|.html>\n"
      << "                      서식 표시를 빼거나(TXT) 굵게·밑줄·정렬·쪽으로\n"
      << "                      바꿔(HTML) 내보냄\n"
      << "  terdoc --redraw-eval <보고서 폴더>\n"
      << "                      화면 부분 갱신의 전송량 비교 (1차, 2차)\n"
      << "  terdoc --perf-eval <보고서 폴더> [모델 파일]\n"
      << "                      편집 버퍼(piece table과 문자열)와 편집기의 시간,\n"
      << "                      최대 메모리 측정\n"
      << "AI 도우미:\n"
      << "  terdoc --search <폴더> <질의> [tfidf|bm25|tf]\n"
      << "                      지난 보고서에서 비슷한 문단 찾기 (초성도 됨)\n"
      << "  terdoc --search-eval <폴더> <질의 파일>\n"
      << "                      TF·TF-IDF·BM25 검색 정확도 비교와 교차 검증\n"
      << "  terdoc --train <학습 파일> <평가 파일> <모델 파일>\n"
      << "                      장애 유형 분류 DNN 학습과 평가\n"
      << "  terdoc --train-eval <학습 파일> <평가 파일>\n"
      << "                      검증용 분리로 에폭·가중치 감쇠 고르기, 5겹 교차 검증\n"
      << "  terdoc --classify <모델 파일> <문장>\n"
      << "                      문장의 장애 유형 분류\n"
      << "  terdoc --logs <로그 파일> [시작-끝]\n"
      << "                      로그를 묶어 새로 나옴·급증·오류 요약\n"
      << "  terdoc --log-eval <정답 표.csv>... [--st 기준]\n"
      << "                      Loghub 정답으로 로그 묶음 정확도 비교\n"
      << "  terdoc --draft <폴더> <문서> [모델 파일]\n"
      << "                      지난 보고서의 조치 문장을 근거와 함께 고르기\n"
      << "  terdoc --draft-eval <폴더> <질의 파일>\n"
      << "                      조치 초안 고르기와 근거 검증 평가\n"
      << "편집 키:\n"
      << "  Ctrl+S 저장  Ctrl+Q 끝내기  Ctrl+K 한/영 전환\n"
      << "  Ctrl+T 장애 보고서 양식 (일시, 장비 이름, 유형을 채움.\n"
      << "         양식이 이미 있으면 유형 칸만 다시 채움)\n"
      << "  Ctrl+Z 되돌리기  Ctrl+Y 다시 실행\n"
      << "  Shift+방향키 또는 Ctrl+B 블록 선택  Ctrl+A 전체 선택\n"
      << "  Ctrl+C 복사  Ctrl+X 잘라내기  Ctrl+V 붙여넣기\n"
      << "  Ctrl+E 굵게  Ctrl+U 밑줄 (선택한 글을 **굵게**, __밑줄__로 표시.\n"
      << "         다시 누르면 끔)\n"
      << "  Ctrl+D 문단 정렬 (왼쪽 → 가운데 ->글<- → 오른쪽 ->글->)\n"
      << "  Ctrl+P 쪽 나누기 (\"--- 쪽 나눔 ---\" 줄을 넣음)\n"
      << "  Ctrl+F 찾기 (Enter·↓ 다음, ↑ 이전, Esc 끝)  Ctrl+G 다음 찾기\n"
      << "  Ctrl+R 바꾸기 (Tab 칸 바꿈, Enter 바꾸고 다음, Ctrl+A 모두 바꾸기)\n"
      << "  Ctrl+L 지금 문단과 비슷한 지난 기록 3개 (문서가 있는 폴더에서 찾음,\n"
      << "         ↑↓ 고르기, Enter 출처와 함께 인용 넣기, Esc 닫기)\n"
      << "  Ctrl+N 조치 초안 (증상 칸, 로그 요약, 유형으로 지난 보고서의 조치\n"
      << "         문장 3개를 고르고 출처와 검증 상태를 붙임. Enter 넣기)\n"
      << "  Ctrl+W 명령 기록 (명령의 실행 결과, @파일 시작-끝은 로그 구간,\n"
      << "         #파일 [시작-끝]은 로그 요약을 시각·해시와 함께 넣음)\n"
      << "상태 표시줄의 장애 유형은 지금 폴더의 model.bin(--train으로 저장)을\n"
      << "쓰고, 없으면 실행 파일 옆의 model.bin을 씀. 가장 높은 확률이 0.5 미만이면\n"
      << "\"유형 미정\"과 후보 2개를 보여 줌\n";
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

// 유형 분류 모델 파일. 지금 폴더에 없으면 실행 파일과 같은 폴더(bin/)에서 찾음.
// 미리 빌드한 bin/terdoc을 다른 폴더에서 실행해도 함께 올린 모델을 쓰기 위함.
std::string ModelPath(const std::string& program) {
  namespace fs = std::filesystem;
  std::error_code error;
  if (fs::exists(fs::u8path(kModelFile), error)) return kModelFile;
  const fs::path beside = fs::u8path(program).parent_path() / kModelFile;
  if (!program.empty() && fs::exists(beside, error)) return beside.u8string();
  return kModelFile;
}

// 문서 편집 화면을 실행함. 키를 누를 때마다 바뀐 줄만 다시 그림.
int RunEditor(const std::string& path, const std::string& model) {
  terdoc::Editor editor(path);
  editor.set_model_path(model);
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
  const std::string model = ModelPath(args.empty() ? "" : args[0]);
  if (args.size() < 2) return RunEditor(kDefaultFile, model);
  const std::string& option = args[1];
  if (option == "--version") {
    std::cout << "terdoc " << kVersion << "\n";
    return 0;
  }
  if (option == "--keys") return RunKeyViewer();
  const std::vector<std::string> rest(args.begin() + 2, args.end());
  if (option == "--verify") {
    return terdoc::RunVerifyCommand(rest, std::cout, std::cerr);
  }
  if (option == "--search") {
    return terdoc::RunSearchCommand(rest, std::cout, std::cerr);
  }
  if (option == "--search-eval") {
    return terdoc::RunSearchEvalCommand(rest, std::cout, std::cerr);
  }
  if (option == "--train") {
    return terdoc::RunTrainCommand(rest, std::cout, std::cerr);
  }
  if (option == "--train-eval") {
    return terdoc::RunTrainEvalCommand(rest, std::cout, std::cerr);
  }
  if (option == "--classify") {
    return terdoc::RunClassifyCommand(rest, std::cout, std::cerr);
  }
  if (option == "--logs") {
    return terdoc::RunLogSummaryCommand(rest, std::cout, std::cerr);
  }
  if (option == "--log-eval") {
    return terdoc::RunLogEvalCommand(rest, std::cout, std::cerr);
  }
  if (option == "--draft") {
    return terdoc::RunDraftCommand(rest, std::cout, std::cerr);
  }
  if (option == "--draft-eval") {
    return terdoc::RunDraftEvalCommand(rest, std::cout, std::cerr);
  }
  if (option == "--export") {
    return terdoc::RunExportCommand(rest, std::cout, std::cerr);
  }
  if (option == "--perf-eval") {
    return terdoc::RunPerfEvalCommand(rest, std::cout, std::cerr);
  }
  if (option == "--redraw-eval") {
    return terdoc::RunRedrawEvalCommand(rest, std::cout, std::cerr);
  }
  if (option == "--help" || option == "-h") {
    PrintUsage();
    return 0;
  }
  if (!option.empty() && option[0] == '-') {
    PrintUsage();
    return 1;
  }
  return RunEditor(option, model);
}
