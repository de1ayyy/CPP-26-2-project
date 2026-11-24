#include "edit/cursor_motion.h"

#include <algorithm>

#include "text/utf8.h"

namespace terdoc {
namespace {

// 단어를 나누는 공백 (전각 공백 포함). 줄바꿈은 따로 다룸.
bool IsSpace(char32_t ch) { return ch == U' ' || ch == U'\t' || ch == 0x3000; }

bool IsWordChar(char32_t ch) { return !IsSpace(ch) && ch != U'\n'; }

}  // namespace

std::size_t LineStart(const std::u32string& text, std::size_t position) {
  position = std::min(position, text.size());
  while (position > 0 && text[position - 1] != U'\n') --position;
  return position;
}

std::size_t LineEnd(const std::u32string& text, std::size_t position) {
  while (position < text.size() && text[position] != U'\n') ++position;
  return position;
}

int ColumnOf(const std::u32string& text, std::size_t position) {
  position = std::min(position, text.size());
  int column = 0;
  for (std::size_t i = LineStart(text, position); i < position; ++i) {
    column += DisplayWidth(text[i]);
  }
  return column;
}

std::size_t PositionAtColumn(const std::u32string& text, std::size_t line_start,
                             int column) {
  std::size_t position = line_start;
  int width = 0;
  while (position < text.size() && text[position] != U'\n') {
    const int next = width + DisplayWidth(text[position]);
    if (next > column) break;
    width = next;
    ++position;
  }
  return position;
}

std::size_t MoveLines(const std::u32string& text, std::size_t position,
                      int lines, int column) {
  std::size_t start = LineStart(text, position);
  for (; lines < 0 && start > 0; ++lines) start = LineStart(text, start - 1);
  for (; lines > 0; --lines) {
    const std::size_t end = LineEnd(text, start);
    if (end == text.size()) break;
    start = end + 1;
  }
  return PositionAtColumn(text, start, column);
}

std::size_t NextWord(const std::u32string& text, std::size_t position) {
  if (position >= text.size()) return text.size();
  if (text[position] == U'\n') return position + 1;
  while (position < text.size() && IsWordChar(text[position])) ++position;
  while (position < text.size() && IsSpace(text[position])) ++position;
  return position;
}

std::size_t PreviousWord(const std::u32string& text, std::size_t position) {
  position = std::min(position, text.size());
  if (position == 0) return 0;
  if (text[position - 1] == U'\n') return position - 1;
  while (position > 0 && IsSpace(text[position - 1])) --position;
  while (position > 0 && IsWordChar(text[position - 1])) --position;
  return position;
}

}  // namespace terdoc
