#include "terminal/screen.h"

#include <cstddef>

#include "terminal/terminal.h"

namespace terdoc {

std::string Screen::Render(const std::vector<std::string>& lines,
                           int cursor_row, int cursor_col) {
  std::string out = ansi::HideCursor();
  const bool full = shown_.size() != lines.size();
  if (full) out += ansi::ClearScreen();

  last_redrawn_rows_ = 0;
  for (std::size_t row = 0; row < lines.size(); ++row) {
    if (!full && shown_[row] == lines[row]) continue;  // 그대로인 줄은 건너뜀
    out += ansi::MoveTo(static_cast<int>(row) + 1, 1);
    out += lines[row];
    out += ansi::Reset();
    out += ansi::ClearLine();  // 이전 내용이 더 길었으면 남은 부분을 지움
    ++last_redrawn_rows_;
  }
  shown_ = lines;

  out += ansi::MoveTo(cursor_row, cursor_col);
  out += ansi::ShowCursor();
  return out;
}

}  // namespace terdoc
