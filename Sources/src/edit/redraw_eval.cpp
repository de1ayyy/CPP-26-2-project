#include "edit/redraw_eval.h"

#include <cstdio>
#include <filesystem>
#include <ostream>

#include "file/document_file.h"
#include "terminal/terminal.h"
#include "terminal/screen.h"
#include "terminal/virtual_terminal.h"
#include "text/utf8.h"

namespace terdoc {
namespace {

constexpr int kMethods = 5;
const char* const kMethodNames[kMethods] = {"전체", "1차", "글자 단위",
                                            "화면 밀기", "2차"};

// 1차와 같은 측정 조건 (진척 보고서 1의 80×18 화면)
constexpr ScreenSize kEvalSize = {18, 80};

std::vector<Key> Repeat(KeyType type, int times) {
  return std::vector<Key>(static_cast<std::size_t>(times), Key::Of(type));
}

std::vector<Key> Letters(const std::string& keys) {
  std::vector<Key> out;
  for (CodePoint ch : DecodeUtf8(keys)) out.push_back(Key::Char(ch));
  return out;
}

std::vector<Key> Join(std::vector<std::vector<Key>> parts) {
  std::vector<Key> out;
  for (const std::vector<Key>& part : parts) {
    out.insert(out.end(), part.begin(), part.end());
  }
  return out;
}

std::string PadRight(const std::string& text, int width) {
  const int shown = DisplayWidth(text);
  return text + std::string(shown < width ? width - shown : 0, ' ');
}

std::string Number(double value, int digits) {
  char buffer[32];
  std::snprintf(buffer, sizeof(buffer), "%.*f", digits, value);
  return buffer;
}

// 문서를 임시 폴더에 두고 지움
class EvalFolder {
 public:
  explicit EvalFolder(const std::string& parent)
      : path_(std::filesystem::u8path(parent) / "terdoc_redraw_eval") {
    std::error_code ignored;
    std::filesystem::remove_all(path_, ignored);
    std::filesystem::create_directories(path_, ignored);
  }
  ~EvalFolder() {
    std::error_code ignored;
    std::filesystem::remove_all(path_, ignored);
  }
  std::string File(const std::string& name) const {
    return (path_ / name).u8string();
  }

 private:
  std::filesystem::path path_;
};

// 비교 기준: 화면을 지우고 모든 줄을 다시 씀
std::string FullRedraw(const Editor::View& view) {
  std::string out = std::string(ansi::HideCursor()) + ansi::ClearScreen();
  for (std::size_t row = 0; row < view.lines.size(); ++row) {
    out += ansi::MoveTo(static_cast<int>(row) + 1, 1) + view.lines[row] +
           ansi::Reset();
  }
  return out + ansi::MoveTo(view.cursor_row, view.cursor_col) +
         ansi::ShowCursor();
}

}  // namespace

std::vector<RedrawResult> MeasureRedraw(const RedrawCase& test,
                                        ScreenSize size,
                                        const std::string& folder) {
  std::vector<RedrawResult> results(kMethods);
  EvalFolder temp(folder);
  const std::string path = temp.File("eval.tdoc");
  std::string error;
  if (!SaveDocument(path, test.text, error)) return results;
  Editor editor(path);
  if (!editor.Open(error)) return results;
  for (const Key& key : test.setup) editor.HandleKey(key);

  std::vector<Screen> screens = {
      Screen({false, false}), Screen({false, false}), Screen({true, false}),
      Screen({false, true}), Screen({true, true})};
  std::vector<VirtualTerminal> terminals(
      kMethods, VirtualTerminal(size.rows, size.cols));
  auto draw = [&](bool count) {
    const Editor::View view = editor.Draw(size);
    const VirtualTerminal expected =
        VirtualTerminal::Painted(size.rows, size.cols, view.lines);
    for (int m = 0; m < kMethods; ++m) {
      const std::string out =
          m == 0 ? FullRedraw(view)
                 : screens[m].Render(view.lines, view.cursor_row,
                                     view.cursor_col);
      terminals[m].Feed(out);
      if (!count) continue;
      results[m].bytes += static_cast<long long>(out.size());
      if (!terminals[m].SameScreen(expected)) ++results[m].mismatches;
    }
  };
  draw(false);
  for (const Key& key : test.keys) {
    editor.HandleKey(key);
    draw(true);
  }
  return results;
}

int RunRedrawEvalCommand(const std::vector<std::string>& args,
                         std::ostream& out, std::ostream& err) {
  if (args.size() != 1) {
    err << "사용법: terdoc --redraw-eval <보고서 폴더>\n";
    return 1;
  }
  // 예시 보고서의 본문을 이어 붙여 문서를 만듦
  const char* const names[] = {
      "r01_disk_log_full.tdoc",  "r02_disk_inode.tdoc",
      "r03_memory_oom.tdoc",     "r04_memory_swap.tdoc",
      "r05_network_dns.tdoc",    "r06_network_lb_timeout.tdoc"};
  std::vector<std::u32string> bodies;
  for (const char* name : names) {
    std::u32string text;
    const std::string path =
        (std::filesystem::u8path(args[0]) / name).u8string();
    if (LoadDocument(path, text) != LoadResult::kOk) {
      err << "보고서를 읽을 수 없음: " << path << "\n";
      return 1;
    }
    bodies.push_back(text);
  }
  std::u32string one = bodies[0];  // 16줄 문서 (1차 측정과 같은 줄 수)
  std::u32string many;             // 96줄 문서 (화면을 넘김)
  for (const std::u32string& body : bodies) many += body;

  const std::vector<Key> top = {Key::CtrlOf(KeyType::kHome)};
  const std::vector<Key> hangul = Letters("elxmzmrk rkemr");  // 디스크가 가득
  const std::vector<RedrawCase> cases = {
      {"줄 끝에 한글 입력", one,
       Join({top, Repeat(KeyType::kDown, 4), {Key::Of(KeyType::kEnd)}}),
       hangul},
      {"줄 가운데에 한글 입력", one,
       Join({top, Repeat(KeyType::kDown, 6), Repeat(KeyType::kRight, 10)}),
       hangul},
      {"Enter로 줄 나누기", one,
       Join({top, Repeat(KeyType::kDown, 2), {Key::Of(KeyType::kEnd)}}),
       Repeat(KeyType::kEnter, 5)},
      {"Backspace로 줄 합치기", one,
       Join({top, Repeat(KeyType::kDown, 8)}),
       Repeat(KeyType::kBackspace, 5)},
      {"↓로 화면 넘기기", many, top, Repeat(KeyType::kDown, 60)},
      {"↑로 화면 되돌리기", many,
       Join({top, Repeat(KeyType::kDown, 60)}), Repeat(KeyType::kUp, 60)},
      {"PgDn", many, top, Repeat(KeyType::kPageDown, 4)},
  };

  out << "화면 다시 그리기 전송량 (" << kEvalSize.cols << "×"
      << kEvalSize.rows << " 화면, 키 하나당 평균 바이트)\n";
  out << PadRight("상황", 24) << PadRight("키", 5);
  for (const char* name : kMethodNames) out << PadRight(name, 11);
  out << "2차/전체\n";
  std::vector<long long> totals(kMethods, 0);
  int total_keys = 0;
  std::vector<int> mismatches(kMethods, 0);
  const std::string folder = std::filesystem::temp_directory_path().u8string();
  for (const RedrawCase& test : cases) {
    const std::vector<RedrawResult> results =
        MeasureRedraw(test, kEvalSize, folder);
    const int keys = static_cast<int>(test.keys.size());
    out << PadRight(test.name, 24) << PadRight(std::to_string(keys), 5);
    for (int m = 0; m < kMethods; ++m) {
      out << PadRight(Number(static_cast<double>(results[m].bytes) / keys, 0),
                      11);
      totals[m] += results[m].bytes;
      mismatches[m] += results[m].mismatches;
    }
    out << Number(100.0 * results[4].bytes / results[0].bytes, 1) << "%\n";
    total_keys += keys;
  }
  out << PadRight("모든 상황", 24) << PadRight(std::to_string(total_keys), 5);
  for (int m = 0; m < kMethods; ++m) {
    out << PadRight(Number(static_cast<double>(totals[m]) / total_keys, 0),
                    11);
  }
  out << Number(100.0 * totals[4] / totals[0], 1) << "%\n";
  out << "1차는 전체의 " << Number(100.0 * totals[1] / totals[0], 1)
      << "%, 2차는 " << Number(100.0 * totals[4] / totals[0], 1)
      << "%를 보냄. 9600bps 회선에서 키 하나에 1차 "
      << Number(totals[1] * 10.0 / 9600 * 1000 / total_keys, 0) << "ms, 2차 "
      << Number(totals[4] * 10.0 / 9600 * 1000 / total_keys, 0) << "ms\n";
  out << "가상 터미널 검사 (키 " << total_keys
      << "번 가운데 화면 전체를 그린 것과 다른 화면이 된 수):";
  for (int m = 1; m < kMethods; ++m) {
    out << (m == 1 ? " " : ", ") << kMethodNames[m] << " " << mismatches[m];
  }
  out << "\n";
  return mismatches[4] == 0 ? 0 : 1;
}

}  // namespace terdoc
