#include "terminal/virtual_terminal.h"

#include <cstddef>

#include "terminal/terminal.h"
#include "text/utf8.h"

namespace terdoc {

VirtualTerminal::VirtualTerminal(int rows, int cols)
    : rows_(rows),
      cols_(cols),
      cells_(static_cast<std::size_t>(rows),
             std::vector<Cell>(static_cast<std::size_t>(cols))),
      bottom_(rows - 1) {}

VirtualTerminal VirtualTerminal::Painted(
    int rows, int cols, const std::vector<std::string>& lines) {
  VirtualTerminal screen(rows, cols);
  for (std::size_t row = 0; row < lines.size(); ++row) {
    screen.Feed(ansi::MoveTo(static_cast<int>(row) + 1, 1) + lines[row] +
                ansi::Reset());
  }
  return screen;
}

void VirtualTerminal::Feed(const std::string& bytes) {
  std::size_t i = 0;
  while (i < bytes.size()) {
    const unsigned char byte = static_cast<unsigned char>(bytes[i]);
    if (byte == 0x1b) {
      if (i + 1 >= bytes.size() || bytes[i + 1] != '[') {
        ++unknown_;
        ++i;
        continue;
      }
      std::size_t end = i + 2;
      while (end < bytes.size() &&
             (static_cast<unsigned char>(bytes[end]) < 0x40 ||
              static_cast<unsigned char>(bytes[end]) > 0x7E)) {
        ++end;
      }
      if (end >= bytes.size()) {
        ++unknown_;
        return;
      }
      Control(bytes.substr(i + 2, end - i - 2), bytes[end]);
      i = end + 1;
      continue;
    }
    if (byte == '\r') {
      col_ = 0;
      wrap_pending_ = false;
      ++i;
      continue;
    }
    if (byte == '\n') {
      LineFeed();
      ++i;
      continue;
    }
    std::size_t length = 1;
    if ((byte & 0xE0) == 0xC0) length = 2;
    if ((byte & 0xF0) == 0xE0) length = 3;
    if ((byte & 0xF8) == 0xF0) length = 4;
    if (i + length > bytes.size()) length = bytes.size() - i;
    const std::string text = bytes.substr(i, length);
    const std::vector<CodePoint> code = DecodeUtf8(text);
    Put(text, code.empty() ? 0 : DisplayWidth(code[0]));
    i += length;
  }
}

void VirtualTerminal::Put(const std::string& text, int width) {
  if (width == 0) {  // 앞 칸의 글자에 붙음
    int col = wrap_pending_ ? col_ : col_ - 1;
    if (col >= 0 && cells_[row_][col].tail) --col;
    if (col >= 0) cells_[row_][col].text += text;
    return;
  }
  if (wrap_pending_ || col_ + width > cols_) {
    col_ = 0;
    LineFeed();
  }
  std::vector<Cell>& line = cells_[row_];
  // 폭 2칸 글자의 반쪽을 덮으면 나머지 반쪽도 지움
  for (int c = col_; c < col_ + width; ++c) {
    if (line[c].tail && c > 0) line[c - 1] = Cell();
    if (c + 1 < cols_ && line[c + 1].tail) line[c + 1] = Cell();
  }
  line[col_] = {text, attr_, false};
  if (width == 2) line[col_ + 1] = {"", attr_, true};
  col_ += width;
  if (col_ >= cols_) {
    col_ = cols_ - 1;
    wrap_pending_ = true;
  }
}

void VirtualTerminal::Control(const std::string& params, char final) {
  if (!params.empty() && params[0] == '?') return;  // 커서 보이기, 다른 화면
  switch (final) {
    case 'H':
      row_ = Param(params, 0, 1) - 1;
      col_ = Param(params, 1, 1) - 1;
      if (row_ >= rows_) row_ = rows_ - 1;
      if (col_ >= cols_) col_ = cols_ - 1;
      wrap_pending_ = false;
      break;
    case 'K':
      if (Param(params, 0, 0) != 0) {
        ++unknown_;
        break;
      }
      Erase(row_, col_, cols_);
      wrap_pending_ = false;
      break;
    case 'J':
      if (Param(params, 0, 0) != 2) {
        ++unknown_;
        break;
      }
      for (int r = 0; r < rows_; ++r) Erase(r, 0, cols_);
      break;
    case 'm':
      if (!ansi::ApplySgr(params, attr_)) ++unknown_;
      break;
    case 'r':
      top_ = Param(params, 0, 1) - 1;
      bottom_ = Param(params, 1, rows_) - 1;
      if (top_ < 0 || bottom_ >= rows_ || top_ >= bottom_) {
        top_ = 0;
        bottom_ = rows_ - 1;
      }
      row_ = 0;  // DECSTBM은 커서를 맨 앞으로 옮김
      col_ = 0;
      wrap_pending_ = false;
      break;
    case '@':
      InsertCells(Param(params, 0, 1));
      break;
    case 'P':
      DeleteCells(Param(params, 0, 1));
      break;
    case 'S':
      ScrollUp(Param(params, 0, 1));
      break;
    case 'T':
      ScrollDown(Param(params, 0, 1));
      break;
    default:
      ++unknown_;
  }
}

void VirtualTerminal::Erase(int row, int from, int to) {
  std::vector<Cell>& line = cells_[row];
  if (from > 0 && from < cols_ && line[from].tail) line[from - 1] = Cell();
  for (int c = from; c < to; ++c) {
    line[c] = Cell();
    line[c].attr = attr_ & ansi::kReverse;  // 지운 칸은 지금 배경색을 씀
  }
}

void VirtualTerminal::InsertCells(int count) {
  std::vector<Cell>& line = cells_[row_];
  if (line[col_].tail && col_ > 0) line[col_ - 1] = Cell();
  for (int c = cols_ - 1; c >= col_; --c) {
    line[c] = c - count >= col_ ? line[c - count] : Cell();
  }
  // 밀려서 오른쪽 끝 칸에 앞 반쪽만 남은 폭 2칸 글자는 지움
  Cell& last = line[cols_ - 1];
  const std::vector<CodePoint> code = DecodeUtf8(last.text);
  if (!last.tail && !code.empty() && DisplayWidth(code[0]) == 2) {
    last = Cell();
  }
  wrap_pending_ = false;
}

void VirtualTerminal::DeleteCells(int count) {
  std::vector<Cell>& line = cells_[row_];
  if (line[col_].tail && col_ > 0) line[col_ - 1] = Cell();
  for (int c = col_; c < cols_; ++c) {
    line[c] = c + count < cols_ ? line[c + count] : Cell();
  }
  if (line[col_].tail) line[col_] = Cell();  // 앞 반쪽을 지운 글자
  wrap_pending_ = false;
}

void VirtualTerminal::ScrollUp(int count) {
  for (int n = 0; n < count; ++n) {
    for (int r = top_; r < bottom_; ++r) cells_[r] = cells_[r + 1];
    cells_[bottom_].assign(static_cast<std::size_t>(cols_), Cell());
    Erase(bottom_, 0, cols_);
  }
}

void VirtualTerminal::ScrollDown(int count) {
  for (int n = 0; n < count; ++n) {
    for (int r = bottom_; r > top_; --r) cells_[r] = cells_[r - 1];
    Erase(top_, 0, cols_);
  }
}

void VirtualTerminal::LineFeed() {
  wrap_pending_ = false;
  if (row_ == bottom_) {
    ScrollUp(1);
  } else if (row_ < rows_ - 1) {
    ++row_;
  }
}

int VirtualTerminal::Param(const std::string& params, int index,
                           int fallback) const {
  std::size_t start = 0;
  for (int i = 0; i < index; ++i) {
    start = params.find(';', start);
    if (start == std::string::npos) return fallback;
    ++start;
  }
  std::size_t end = params.find(';', start);
  if (end == std::string::npos) end = params.size();
  if (end == start) return fallback;
  int value = 0;
  for (std::size_t i = start; i < end; ++i) {
    if (params[i] < '0' || params[i] > '9') return fallback;
    value = value * 10 + (params[i] - '0');
  }
  return value == 0 ? fallback : value;
}

bool VirtualTerminal::SameScreen(const VirtualTerminal& other) const {
  if (rows_ != other.rows_ || cols_ != other.cols_) return false;
  for (int r = 0; r < rows_; ++r) {
    for (int c = 0; c < cols_; ++c) {
      const Cell& a = cells_[r][c];
      const Cell& b = other.cells_[r][c];
      if (a.text != b.text || a.attr != b.attr || a.tail != b.tail) {
        return false;
      }
    }
  }
  return true;
}

std::string VirtualTerminal::Row(int row) const {
  std::string out;
  for (const Cell& cell : cells_[row - 1]) {
    if (cell.tail) continue;
    if (cell.attr == 0) {
      out += cell.text;
    } else {
      out += "[" + std::to_string(cell.attr) + "|" + cell.text + "]";
    }
  }
  return out;
}

}  // namespace terdoc
