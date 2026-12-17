#include "terminal/screen.h"

#include <cstddef>

#include "terminal/terminal.h"
#include "text/utf8.h"

namespace terdoc {
namespace {

// 화면 한 칸에 놓이는 글자 (뒤에 붙는 폭 0 글자 포함)
struct Cell {
  std::size_t begin = 0;  // 줄 문자열에서 이 글자가 시작하는 바이트
  std::string text;
  int attr = 0;
  int width = 0;
};

struct ParsedRow {
  std::vector<Cell> cells;
  int width = 0;     // 화면 칸 수
  int end_attr = 0;  // 줄 끝의 속성
  bool known = true;  // 모르는 제어 문자열이 없으면 true
};

// UTF-8 첫 바이트로 글자의 바이트 수를 구함
std::size_t CharLength(unsigned char lead) {
  if (lead < 0x80) return 1;
  if ((lead & 0xE0) == 0xC0) return 2;
  if ((lead & 0xF0) == 0xE0) return 3;
  if ((lead & 0xF8) == 0xF0) return 4;
  return 1;
}

// 줄 문자열을 칸마다 글자와 속성으로 나눔
ParsedRow ParseRow(const std::string& line) {
  ParsedRow row;
  int attr = 0;
  std::size_t i = 0;
  while (i < line.size()) {
    if (line[i] == '\x1b') {
      std::size_t end = i + 1;
      if (end < line.size() && line[end] == '[') {
        ++end;
        while (end < line.size() &&
               (static_cast<unsigned char>(line[end]) < 0x40 ||
                static_cast<unsigned char>(line[end]) > 0x7E)) {
          ++end;
        }
      }
      if (end >= line.size() || line[end] != 'm' ||
          !ansi::ApplySgr(line.substr(i + 2, end - i - 2), attr)) {
        row.known = false;
        return row;
      }
      i = end + 1;
      continue;
    }
    std::size_t length = CharLength(static_cast<unsigned char>(line[i]));
    if (i + length > line.size()) length = line.size() - i;
    const std::string text = line.substr(i, length);
    const std::vector<CodePoint> code = DecodeUtf8(text);
    const int width = code.empty() ? 0 : DisplayWidth(code[0]);
    if (width == 0 && !row.cells.empty()) {
      row.cells.back().text += text;  // 앞 글자에 붙는 글자
    } else {
      row.cells.push_back({i, text, attr, width});
      row.width += width;
    }
    i += length;
  }
  row.end_attr = attr;
  return row;
}

// 줄들을 shown 안에서 plan대로 밀고, 새로 생긴 줄은 비움
void ApplyScroll(const ScrollPlan& plan, std::vector<std::string>& shown) {
  if (plan.count > 0) {
    for (int r = plan.top; r <= plan.bottom; ++r) {
      shown[r] = r + plan.count <= plan.bottom ? shown[r + plan.count] : "";
    }
  } else if (plan.count < 0) {
    const int k = -plan.count;
    for (int r = plan.bottom; r >= plan.top; --r) {
      shown[r] = r - k >= plan.top ? shown[r - k] : "";
    }
  }
}

std::string ScrollSequence(const ScrollPlan& plan) {
  const int k = plan.count > 0 ? plan.count : -plan.count;
  std::string out = "\x1b[" + std::to_string(plan.top + 1) + ";" +
                    std::to_string(plan.bottom + 1) + "r";  // 스크롤 영역
  out += "\x1b[";
  if (k != 1) out += std::to_string(k);
  out += plan.count > 0 ? "S" : "T";  // 위로 밀기(SU), 아래로 밀기(SD)
  out += "\x1b[r";                    // 영역을 화면 전체로 되돌림
  return out;
}

}  // namespace

std::vector<ScrollPlan> GuessScrolls(const std::vector<std::string>& before,
                                     const std::vector<std::string>& after) {
  std::vector<ScrollPlan> plans;
  const int n = static_cast<int>(
      before.size() < after.size() ? before.size() : after.size());
  for (int direction : {1, -1}) {
    ScrollPlan best;
    for (int k = 1; k < n; ++k) {
      ScrollPlan plan;
      plan.count = direction * k;
      int first = -1;
      int last = -1;
      for (int i = 0; i < n; ++i) {
        const int from = i + direction * k;  // 밀기 전에 이 줄이 있던 자리
        if (from < 0 || from >= n) continue;
        if (after[i] == before[i] || after[i] != before[from]) continue;
        if (first < 0) first = i;
        last = i;
        ++plan.matched;
      }
      if (plan.matched <= best.matched) continue;
      // 맞는 줄과 그 줄이 있던 자리를 모두 덮는 영역
      plan.top = direction > 0 ? first : first - k;
      plan.bottom = direction > 0 ? last + k : last;
      best = plan;
    }
    if (best.matched > 0) plans.push_back(best);
  }
  return plans;
}

std::string Screen::Render(const std::vector<std::string>& lines,
                           int cursor_row, int cursor_col) {
  std::string out = ansi::HideCursor();
  const bool full = shown_.size() != lines.size();
  std::vector<std::string> before = shown_;
  if (full) {
    out += ansi::ClearScreen();
    before.assign(lines.size(), "");  // 지운 화면은 빈 줄로 봄
  }

  // 밀지 않고 그리기와 밀고 그리기 가운데 출력이 가장 짧은 것을 고름
  int redrawn = 0;
  std::string best = Draw(lines, ScrollPlan(), before,
                          full && !options_.char_diff, redrawn);
  last_scrolled_rows_ = 0;
  if (!full && options_.scroll) {
    for (const ScrollPlan& plan : GuessScrolls(before, lines)) {
      int plan_redrawn = 0;
      std::string drawn = Draw(lines, plan, before, false, plan_redrawn);
      if (drawn.size() < best.size()) {
        best = drawn;
        redrawn = plan_redrawn;
        last_scrolled_rows_ = plan.count;
      }
    }
  }
  out += best;
  last_redrawn_rows_ = redrawn;
  shown_ = lines;

  out += ansi::MoveTo(cursor_row, cursor_col);
  out += ansi::ShowCursor();
  return out;
}

std::string Screen::Draw(const std::vector<std::string>& lines,
                         const ScrollPlan& plan,
                         std::vector<std::string> shown, bool all,
                         int& redrawn) const {
  std::string out;
  if (plan.count != 0) {
    out += ScrollSequence(plan);
    ApplyScroll(plan, shown);
  }
  redrawn = 0;
  for (std::size_t row = 0; row < lines.size(); ++row) {
    if (!all && shown[row] == lines[row]) continue;  // 그대로인 줄은 건너뜀
    const std::string drawn =
        DrawRow(static_cast<int>(row) + 1, shown[row], lines[row]);
    if (drawn.empty()) continue;
    out += drawn;
    ++redrawn;
  }
  return out;
}

std::string Screen::DrawRow(int row, const std::string& before,
                            const std::string& after) const {
  if (!options_.char_diff) {
    // 1차: 줄 전체를 다시 씀
    return ansi::MoveTo(row, 1) + after + ansi::Reset() + ansi::ClearLine();
  }
  const ParsedRow old_row = ParseRow(before);
  const ParsedRow new_row = ParseRow(after);
  if (!old_row.known || !new_row.known) {
    // 모르는 제어 문자열이 있으면 줄을 먼저 지우고 전체를 씀
    return ansi::MoveTo(row, 1) + ansi::ClearLine() + after + ansi::Reset();
  }
  const std::vector<Cell>& olds = old_row.cells;
  const std::vector<Cell>& news = new_row.cells;
  auto same = [](const Cell& a, const Cell& b) {
    return a.text == b.text && a.attr == b.attr;
  };
  // 앞에서부터 같은 칸 수(prefix)와 그 칸들의 폭
  std::size_t prefix = 0;
  int column = 1;
  while (prefix < olds.size() && prefix < news.size() &&
         same(olds[prefix], news[prefix])) {
    column += news[prefix].width;
    ++prefix;
  }
  const bool tail = prefix < news.size();
  const bool shorter = new_row.width < old_row.width;
  if (!tail && !shorter) return "";  // 보이는 글자가 같음

  // 방법 1: 처음 달라진 칸부터 줄 끝까지 다시 씀
  std::string rewrite = ansi::MoveTo(row, column);
  if (tail) {
    rewrite += ansi::Sgr(news[prefix].attr);  // 건너뛴 칸에서 켜진 속성
    rewrite += after.substr(news[prefix].begin);
    if (new_row.end_attr != 0) rewrite += ansi::Reset();
  }
  // 앞 줄이 더 길었으면 남은 칸을 지움. 줄 끝 칸까지 쓴 뒤에는 지우지 않음
  if (shorter) rewrite += ansi::ClearLine();

  // 방법 2: 뒤에서부터 같은 칸(suffix)은 터미널이 옮기게 하고 가운데만 씀.
  // 가운데가 넓어지면 칸 끼워 넣기(ICH), 좁아지면 쓴 뒤 칸 지우기(DCH).
  std::size_t suffix = 0;
  while (suffix < olds.size() - prefix && suffix < news.size() - prefix &&
         same(olds[olds.size() - 1 - suffix], news[news.size() - 1 - suffix])) {
    ++suffix;
  }
  if (suffix == 0) return rewrite;
  int old_width = 0;
  for (std::size_t i = prefix; i < olds.size() - suffix; ++i) {
    old_width += olds[i].width;
  }
  int new_width = 0;
  for (std::size_t i = prefix; i < news.size() - suffix; ++i) {
    new_width += news[i].width;
  }
  std::string middle = ansi::MoveTo(row, column);
  if (new_width > old_width) {
    middle += "\x1b[" + std::to_string(new_width - old_width) + "@";
  }
  if (new_width > 0) {
    const std::size_t begin = news[prefix].begin;
    const std::size_t end = news[news.size() - suffix].begin;
    const std::string text = after.substr(begin, end - begin);
    const std::string on = ansi::Sgr(news[prefix].attr);
    middle += on + text;
    if (!on.empty() || text.find('\x1b') != std::string::npos) {
      middle += ansi::Reset();
    }
  }
  if (new_width < old_width) {
    middle += "\x1b[" + std::to_string(old_width - new_width) + "P";
  }
  return middle.size() < rewrite.size() ? middle : rewrite;
}

}  // namespace terdoc
