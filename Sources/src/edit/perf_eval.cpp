#include "edit/perf_eval.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <ostream>
#include <random>
#include <system_error>

#include "edit/editor.h"
#include "edit/piece_table.h"
#include "file/document_file.h"
#include "terminal/screen.h"
#include "terminal/terminal.h"
#include "text/utf8.h"

#ifdef _WIN32
#include <windows.h>
#include <psapi.h>
#else
#include <sys/resource.h>
#endif

namespace terdoc {
namespace {

using Clock = std::chrono::steady_clock;

double MillisecondsSince(Clock::time_point start) {
  return std::chrono::duration<double, std::milli>(Clock::now() - start)
      .count();
}

std::size_t Utf8Size(const std::u32string& text) {
  std::size_t bytes = 0;
  for (char32_t ch : text) {
    bytes += ch < 0x80 ? 1 : ch < 0x800 ? 2 : ch < 0x10000 ? 3 : 4;
  }
  return bytes;
}

std::string Number(double value, int digits) {
  char buffer[32];
  std::snprintf(buffer, sizeof(buffer), "%.*f", digits, value);
  return buffer;
}

std::string PadRight(const std::string& text, int width) {
  const int shown = DisplayWidth(text);
  return text + std::string(shown < width ? width - shown : 0, ' ');
}

std::string PadLeft(const std::string& text, int width) {
  const int shown = DisplayWidth(text);
  return std::string(shown < width ? width - shown : 0, ' ') + text;
}

// 키를 넣을 때 쓰는 영문 글쇠를 키 목록으로 (한글 상태에서 두벌식으로 조합됨)
std::vector<Key> Letters(const std::string& keys) {
  std::vector<Key> out;
  for (char c : keys) out.push_back(Key::Char(static_cast<unsigned char>(c)));
  return out;
}

// 측정 문서를 두는 임시 폴더. 만들 때와 끝날 때 비움
class EvalFolder {
 public:
  explicit EvalFolder(const std::string& parent)
      : path_(std::filesystem::u8path(parent) / "terdoc_perf_eval") {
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

// 제안서의 측정 조건: 80×24 터미널
constexpr ScreenSize kEvalSize = {24, 80};

}  // namespace

std::u32string RepeatToSize(const std::vector<std::u32string>& texts,
                            std::size_t bytes) {
  std::u32string out;
  std::size_t size = 0;
  bool any = false;
  for (const std::u32string& text : texts) any = any || !text.empty();
  if (!any) return out;
  while (size < bytes) {
    for (const std::u32string& text : texts) {
      if (size >= bytes) break;
      if (!out.empty()) {
        out += U'\n';
        ++size;
      }
      out += text;
      size += Utf8Size(text);
    }
  }
  return out;
}

BufferResult MeasureBuffer(const std::u32string& text, char32_t ch, int count,
                           bool scattered, unsigned seed) {
  // 넣을 자리를 먼저 정해 두어 두 방법이 같은 자리에 넣고, 자리를 정하는
  // 시간은 재지 않음. 넣을 때마다 문서가 한 글자씩 길어짐
  std::vector<std::size_t> positions(static_cast<std::size_t>(count));
  std::mt19937 random(seed);
  const std::size_t middle = text.size() / 2;
  for (int i = 0; i < count; ++i) {
    const std::size_t length = text.size() + static_cast<std::size_t>(i);
    positions[static_cast<std::size_t>(i)] =
        scattered ? random() % (length + 1)
                  : middle + static_cast<std::size_t>(i);
  }
  const std::u32string piece(1, ch);
  BufferResult result;

  PieceTable table(text);
  Clock::time_point start = Clock::now();
  for (std::size_t position : positions) table.Insert(position, piece);
  result.piece_ms = MillisecondsSince(start);

  std::u32string plain = text;
  start = Clock::now();
  for (std::size_t position : positions) plain.insert(position, piece);
  result.string_ms = MillisecondsSince(start);

  result.same = table.Text() == plain;
  return result;
}

EditorResult MeasureEditor(const std::u32string& text,
                           const std::vector<Key>& keys,
                           const std::string& folder,
                           const std::string& model_path) {
  EditorResult result;
  EvalFolder temp(folder);
  const std::string path = temp.File("perf.tdoc");
  std::string error;
  if (!SaveDocument(path, text, error)) return result;

  // 실행 파일의 RunEditor와 같은 순서: 편집기를 만들고 열고 첫 화면을 그림
  Clock::time_point start = Clock::now();
  Editor editor(path);
  if (!model_path.empty()) editor.set_model_path(model_path);
  if (!editor.Open(error)) return result;
  Screen screen;
  Editor::View view = editor.Draw(kEvalSize);
  std::string output =
      screen.Render(view.lines, view.cursor_row, view.cursor_col);
  result.open_ms = MillisecondsSince(start);

  double total = 0;
  for (const Key& key : keys) {
    start = Clock::now();
    editor.HandleKey(key);
    view = editor.Draw(kEvalSize);
    output = screen.Render(view.lines, view.cursor_row, view.cursor_col);
    const double ms = MillisecondsSince(start);
    total += ms;
    result.key_max_ms = std::max(result.key_max_ms, ms);
  }
  if (!keys.empty()) result.key_average_ms = total / keys.size();
  result.peak_mb = PeakMemoryMb();
  return result;
}

double PeakMemoryMb() {
#ifdef _WIN32
  PROCESS_MEMORY_COUNTERS counters;
  if (!K32GetProcessMemoryInfo(GetCurrentProcess(), &counters,
                               sizeof(counters))) {
    return 0;
  }
  return counters.PeakWorkingSetSize / (1024.0 * 1024.0);
#else
  struct rusage usage;
  if (getrusage(RUSAGE_SELF, &usage) != 0) return 0;
#ifdef __APPLE__
  return usage.ru_maxrss / (1024.0 * 1024.0);  // macOS는 바이트
#else
  return usage.ru_maxrss / 1024.0;  // Linux는 KB
#endif
#endif
}

int RunPerfEvalCommand(const std::vector<std::string>& args, std::ostream& out,
                       std::ostream& err) {
  if (args.empty() || args.size() > 2) {
    err << "사용법: terdoc --perf-eval <보고서 폴더> [모델 파일]\n";
    return 1;
  }
  // 보고서 폴더의 .tdoc 본문을 이름 순서로 모음
  std::vector<std::string> names;
  std::error_code code;
  for (const auto& entry :
       std::filesystem::directory_iterator(std::filesystem::u8path(args[0]),
                                           code)) {
    if (entry.path().extension() == ".tdoc") {
      names.push_back(entry.path().u8string());
    }
  }
  std::sort(names.begin(), names.end());
  std::vector<std::u32string> bodies;
  for (const std::string& name : names) {
    std::u32string text;
    if (LoadDocument(name, text) == LoadResult::kOk) bodies.push_back(text);
  }
  if (code || bodies.empty()) {
    err << "보고서를 읽을 수 없음: " << args[0] << "\n";
    return 1;
  }
  const std::string model = args.size() == 2 ? args[1] : "";
  const std::string folder =
      std::filesystem::temp_directory_path(code).u8string();

  // 편집기 측정: 1MB 문서를 먼저 재서 그때의 최대 메모리가 1MB 편집의 값이 됨
  const std::vector<Key> typing = Letters("elxmzmrk rkemrcna");  // 디스크 가득참
  std::vector<Key> moving(30, Key::Of(KeyType::kDown));
  out << "편집기 (80×24 화면, 키 하나에 키 처리 + 화면 줄 만들기 + 출력 만들기)\n"
      << PadRight("문서", 16) << PadLeft("열기·첫 화면", 14)
      << PadLeft("한글 입력 평균/최대", 22) << PadLeft("↓ 평균/최대", 18)
      << PadLeft("최대 메모리", 13) << "\n";
  for (std::size_t megabytes : {std::size_t(1), std::size_t(10)}) {
    const std::u32string text = RepeatToSize(bodies, megabytes << 20);
    const EditorResult typed = MeasureEditor(text, typing, folder, model);
    const EditorResult moved = MeasureEditor(text, moving, folder, model);
    const std::string label = Number(Utf8Size(text) / 1048576.0, 1) + "MB (" +
                              std::to_string(text.size()) + "자)";
    out << PadRight(label, 16) << PadLeft(Number(typed.open_ms, 1) + "ms", 14)
        << PadLeft(Number(typed.key_average_ms, 2) + " / " +
                       Number(typed.key_max_ms, 2) + "ms",
                   22)
        << PadLeft(Number(moved.key_average_ms, 2) + " / " +
                       Number(moved.key_max_ms, 2) + "ms",
                   18)
        << PadLeft(Number(moved.peak_mb, 1) + "MB", 13) << "\n";
  }

  // 편집 버퍼 측정: 10MB 문서에 한 글자씩 1만 번 넣기
  const std::u32string text = RepeatToSize(bodies, std::size_t(10) << 20);
  constexpr int kInserts = 10000;
  out << "\n편집 버퍼 (" << Number(Utf8Size(text) / 1048576.0, 1)
      << "MB 문서, " << text.size() << "자에 한 글자씩 " << kInserts
      << "번 넣기)\n"
      << PadRight("넣는 자리", 18) << PadLeft("문자열", 12)
      << PadLeft("piece table", 14) << PadLeft("배수", 10)
      << PadLeft("결과", 8) << "\n";
  bool all_same = true;
  for (bool scattered : {true, false}) {
    const BufferResult r = MeasureBuffer(text, U'가', kInserts, scattered, 2026);
    all_same = all_same && r.same;
    const double ratio = r.piece_ms > 0 ? r.string_ms / r.piece_ms : 0;
    out << PadRight(scattered ? "무작위 위치" : "가운데에 이어서", 18)
        << PadLeft(Number(r.string_ms, 1) + "ms", 12)
        << PadLeft(Number(r.piece_ms, 1) + "ms", 14)
        << PadLeft(Number(ratio, 1) + "배", 10)
        << PadLeft(r.same ? "같음" : "다름", 8) << "\n";
  }
  return all_same ? 0 : 1;
}

}  // namespace terdoc
