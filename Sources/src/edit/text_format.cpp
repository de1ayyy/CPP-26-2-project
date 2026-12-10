#include "edit/text_format.h"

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

}  // namespace terdoc
