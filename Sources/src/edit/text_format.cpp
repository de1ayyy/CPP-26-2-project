#include "edit/text_format.h"

#include <algorithm>

namespace terdoc {
namespace {

// [line_begin, line_end) 안에서 mark를 앞에서부터 겹치지 않게 찾아 둘씩 짝지음.
// 짝의 표시 글자에는 kStyleMark, 그 사이 글자에는 style을 더함
void MarkPairs(const std::u32string& text, std::size_t line_begin,
               std::size_t line_end, const std::u32string& mark,
               std::uint8_t style, std::vector<std::uint8_t>& styles) {
  std::vector<std::size_t> found;
  const std::size_t size = mark.size();
  for (std::size_t i = line_begin; i + size <= line_end;) {
    if (text.compare(i, size, mark) == 0) {
      found.push_back(i);
      i += size;
    } else {
      ++i;
    }
  }
  // 짝이 없는 마지막 표시는 보통 글자로 둠
  for (std::size_t k = 0; k + 1 < found.size(); k += 2) {
    const std::size_t open = found[k];
    const std::size_t close = found[k + 1];
    for (std::size_t i = open; i < open + size; ++i) styles[i] |= kStyleMark;
    for (std::size_t i = close; i < close + size; ++i) styles[i] |= kStyleMark;
    for (std::size_t i = open + size; i < close; ++i) styles[i] |= style;
  }
}

// [begin, end)의 글자가 모두 style을 가졌으면 true (비었으면 true)
bool AllHave(const std::vector<std::uint8_t>& styles, std::size_t begin,
             std::size_t end, std::uint8_t style) {
  for (std::size_t i = begin; i < end; ++i) {
    if ((styles[i] & style) == 0) return false;
  }
  return true;
}

}  // namespace

std::vector<std::uint8_t> StyleMap(const std::u32string& text) {
  std::vector<std::uint8_t> styles(text.size(), kStylePlain);
  std::size_t line_begin = 0;
  while (line_begin <= text.size()) {
    std::size_t line_end = text.find(U'\n', line_begin);
    if (line_end == std::u32string::npos) line_end = text.size();
    MarkPairs(text, line_begin, line_end, kBoldMark, kStyleBold, styles);
    MarkPairs(text, line_begin, line_end, kUnderlineMark, kStyleUnderline,
              styles);
    // 쪽 나눔 줄은 줄 전체를 흐리게 보이는 표시 글자로 둠
    if (IsPageBreak(text, line_begin, line_end)) {
      for (std::size_t i = line_begin; i < line_end; ++i) {
        styles[i] |= kStyleMark;
      }
    }
    // 정렬 표시(줄 앞뒤 화살표)도 흐리게 보이도록 표시 글자로 둠
    const LineAlign line = AlignOf(text, line_begin, line_end);
    if (line.align != Align::kLeft) {
      for (std::size_t i = line_begin; i < line.content_begin; ++i) {
        styles[i] |= kStyleMark;
      }
      for (std::size_t i = line.content_end; i < line_end; ++i) {
        styles[i] |= kStyleMark;
      }
    }
    line_begin = line_end + 1;
  }
  return styles;
}

bool ToggleFormat(const std::u32string& text, std::size_t begin,
                  std::size_t end, const std::u32string& mark,
                  FormatEdit& edit) {
  if (begin >= end || end > text.size()) return false;
  if (text.find(U'\n', begin) < end) return false;
  const std::uint8_t style =
      mark == kBoldMark ? kStyleBold : kStyleUnderline;
  const std::vector<std::uint8_t> styles = StyleMap(text);
  const std::size_t size = mark.size();

  // 선택이 표시까지 포함함: **글** 전체를 고름
  if (end - begin >= 2 * size && text.compare(begin, size, mark) == 0 &&
      text.compare(end - size, size, mark) == 0 &&
      AllHave(styles, begin, begin + size, kStyleMark) &&
      AllHave(styles, end - size, end, kStyleMark) &&
      AllHave(styles, begin + size, end - size, style)) {
    edit.position = begin;
    edit.length = end - begin;
    edit.text = text.substr(begin + size, end - begin - 2 * size);
    edit.select_begin = begin;
    edit.select_end = end - 2 * size;
    edit.removed = true;
    return true;
  }
  // 선택이 표시 바로 안쪽임: **글**에서 글만 고름
  if (begin >= size && end + size <= text.size() &&
      text.compare(begin - size, size, mark) == 0 &&
      text.compare(end, size, mark) == 0 &&
      AllHave(styles, begin - size, begin, kStyleMark) &&
      AllHave(styles, end, end + size, kStyleMark) &&
      AllHave(styles, begin, end, style)) {
    edit.position = begin - size;
    edit.length = end - begin + 2 * size;
    edit.text = text.substr(begin, end - begin);
    edit.select_begin = begin - size;
    edit.select_end = end - size;
    edit.removed = true;
    return true;
  }
  // 서식 켜기: 앞뒤에 표시를 넣음
  edit.position = begin;
  edit.length = end - begin;
  edit.text = mark + text.substr(begin, end - begin) + mark;
  edit.select_begin = begin + size;
  edit.select_end = end + size;
  edit.removed = false;
  return true;
}

LineAlign AlignOf(const std::u32string& text, std::size_t line_begin,
                  std::size_t line_end) {
  LineAlign line;
  line.content_begin = line_begin;
  line.content_end = line_end;
  const std::size_t open = kAlignOpen.size();
  const std::size_t close = kAlignCenterClose.size();
  // 앞뒤 표시가 겹치지 않을 만큼 길고, 앞이 ->로 시작해야 함
  if (line_end < line_begin + open + close ||
      text.compare(line_begin, open, kAlignOpen) != 0) {
    return line;
  }
  if (text.compare(line_end - close, close, kAlignCenterClose) == 0) {
    line.align = Align::kCenter;
  } else if (text.compare(line_end - close, close, kAlignRightClose) == 0) {
    line.align = Align::kRight;
  } else {
    return line;
  }
  line.content_begin = line_begin + open;
  line.content_end = line_end - close;
  return line;
}

Align NextAlign(Align align) {
  switch (align) {
    case Align::kLeft: return Align::kCenter;
    case Align::kCenter: return Align::kRight;
    case Align::kRight: return Align::kLeft;
  }
  return Align::kLeft;
}

bool SetAlign(const std::u32string& text, std::size_t position, Align align,
              FormatEdit& edit) {
  if (position > text.size()) return false;
  // position이 있는 줄: 앞 줄바꿈 다음부터 다음 줄바꿈 전까지.
  // 앞 줄바꿈이 없으면 rfind가 npos를 돌려주고 1을 더해 0이 됨
  const std::size_t line_begin =
      position == 0 ? 0 : text.rfind(U'\n', position - 1) + 1;
  std::size_t line_end = text.find(U'\n', position);
  if (line_end == std::u32string::npos) line_end = text.size();
  const LineAlign old = AlignOf(text, line_begin, line_end);
  if (old.align == align) return false;

  const std::u32string content =
      text.substr(old.content_begin, old.content_end - old.content_begin);
  std::u32string open;
  std::u32string close;
  if (align == Align::kCenter) {
    open = kAlignOpen;
    close = kAlignCenterClose;
  } else if (align == Align::kRight) {
    open = kAlignOpen;
    close = kAlignRightClose;
  }
  edit.position = line_begin;
  edit.length = line_end - line_begin;
  edit.text = open + content + close;
  edit.removed = align == Align::kLeft;
  // 커서는 본문 안 같은 글자에 둠. 표시 위에 있었으면 본문 처음이나 끝으로
  std::size_t offset = 0;
  if (position > old.content_begin) {
    offset = std::min(position, old.content_end) - old.content_begin;
  }
  edit.select_begin = line_begin + open.size() + offset;
  edit.select_end = edit.select_begin;
  return true;
}

bool IsPageBreak(const std::u32string& text, std::size_t line_begin,
                 std::size_t line_end) {
  return line_end - line_begin == kPageBreak.size() &&
         text.compare(line_begin, kPageBreak.size(), kPageBreak) == 0;
}

std::vector<std::size_t> PageStarts(const std::u32string& text) {
  std::vector<std::size_t> starts{0};
  std::size_t line_begin = 0;
  while (line_begin <= text.size()) {
    std::size_t line_end = text.find(U'\n', line_begin);
    if (line_end == std::u32string::npos) line_end = text.size();
    if (IsPageBreak(text, line_begin, line_end)) {
      // 나눔 줄이 문서 끝이면 다음 쪽은 비어 있고 문서 끝에서 시작함
      starts.push_back(std::min(line_end + 1, text.size()));
    }
    line_begin = line_end + 1;
  }
  return starts;
}

std::size_t PageOf(const std::u32string& text, std::size_t position) {
  const std::vector<std::size_t> starts = PageStarts(text);
  // position보다 크지 않은 시작 위치의 개수가 쪽 번호
  return static_cast<std::size_t>(
      std::upper_bound(starts.begin(), starts.end(), position) -
      starts.begin());
}

std::u32string PageBreakInsertion(const std::u32string& text,
                                  std::size_t position) {
  const bool line_start = position == 0 || text[position - 1] == U'\n';
  return (line_start ? U"" : U"\n") + kPageBreak + U"\n";
}

CharCount CountChars(const std::u32string& text) {
  const std::vector<std::uint8_t> styles = StyleMap(text);
  CharCount count;
  for (std::size_t i = 0; i < text.size(); ++i) {
    if (text[i] == U'\n' || (styles[i] & kStyleMark) != 0) continue;
    ++count.with_spaces;
    if (text[i] != U' ' && text[i] != U'\t') ++count.without_spaces;
  }
  return count;
}

}  // namespace terdoc
