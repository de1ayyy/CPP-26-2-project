// 글자 서식(굵게, 밑줄)과 문단 정렬(왼쪽, 가운데, 오른쪽).
// 서식은 본문 안에 표시 글자로 저장함: **굵게**, __밑줄__,
// 가운데 정렬 ->글<-, 오른쪽 정렬 ->글->, 쪽 나누기는 "--- 쪽 나눔 ---" 줄.
// 파일 형식(TERDOC 1)을 바꾸지 않아도 되고, 다른 편집기로 열어도 읽을 수 있음.
// 표시는 한 줄 안에서만 짝을 지으며, 짝이 없는 표시는 보통 글자로 봄.

#ifndef TERDOC_EDIT_TEXT_FORMAT_H_
#define TERDOC_EDIT_TEXT_FORMAT_H_

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace terdoc {

// 글자 하나의 서식. 여러 값을 비트로 함께 가질 수 있음
enum TextStyle : std::uint8_t {
  kStylePlain = 0,
  kStyleBold = 1,       // **와 ** 사이
  kStyleUnderline = 2,  // __와 __ 사이
  kStyleMark = 4,       // 서식 표시 글자 자체 (화면에서는 흐리게 보여 줌)
};

inline const std::u32string kBoldMark = U"**";
inline const std::u32string kUnderlineMark = U"__";

// 글자마다 서식을 구함. 결과의 크기는 text와 같음
std::vector<std::uint8_t> StyleMap(const std::u32string& text);

// 서식을 켜거나 끌 때 문서에서 바꿀 내용
struct FormatEdit {
  std::size_t position = 0;  // 바꿀 범위 [position, position + length)
  std::size_t length = 0;
  std::u32string text;           // 그 범위에 넣을 글
  std::size_t select_begin = 0;  // 바꾼 뒤 다시 선택할 범위 (표시 안쪽 글)
  std::size_t select_end = 0;
  bool removed = false;  // 서식을 껐으면 true
};

// 선택한 [begin, end)에 mark 서식을 켜거나 끔.
// 이미 그 서식이면(선택이 표시 안쪽이거나 표시까지 포함) 표시를 지우고,
// 아니면 앞뒤에 표시를 넣음. 선택이 비었거나 줄바꿈을 넘으면 false
bool ToggleFormat(const std::u32string& text, std::size_t begin,
                  std::size_t end, const std::u32string& mark,
                  FormatEdit& edit);

// 문단 정렬. 한 줄(줄바꿈 사이)이 한 문단이며, 줄 앞뒤의 화살표로 저장함.
// 앞뒤 화살표가 가운데를 가리키면(->글<-) 가운데, 둘 다 오른쪽을 가리키면
// (->글->) 오른쪽, 표시가 없으면 왼쪽(기본)
enum class Align { kLeft, kCenter, kRight };

inline const std::u32string kAlignOpen = U"->";
inline const std::u32string kAlignCenterClose = U"<-";
inline const std::u32string kAlignRightClose = U"->";

// 줄 하나의 정렬과 표시를 뺀 본문 범위 [content_begin, content_end)
struct LineAlign {
  Align align = Align::kLeft;
  std::size_t content_begin = 0;
  std::size_t content_end = 0;
};

// [line_begin, line_end) 줄의 정렬을 구함. 줄에 줄바꿈이 없어야 함
LineAlign AlignOf(const std::u32string& text, std::size_t line_begin,
                  std::size_t line_end);

// 왼쪽 → 가운데 → 오른쪽 → 왼쪽 순서로 다음 정렬
Align NextAlign(Align align);

// position이 있는 줄의 정렬을 align으로 바꿈. 바꿀 것이 없으면 false.
// edit.select_begin과 select_end는 바꾼 뒤의 커서 자리(본문 안 같은 글자)
bool SetAlign(const std::u32string& text, std::size_t position, Align align,
              FormatEdit& edit);

// 쪽 나누기. 이 글만 있는 줄이 쪽을 나눔(마크다운의 가로줄 ---처럼 읽힘)
inline const std::u32string kPageBreak = U"--- 쪽 나눔 ---";

// [line_begin, line_end) 줄이 쪽 나눔 줄이면 true
bool IsPageBreak(const std::u32string& text, std::size_t line_begin,
                 std::size_t line_end);

// 쪽마다 시작 위치. 첫 쪽은 0, 다음 쪽은 나눔 줄 다음 줄의 처음
std::vector<std::size_t> PageStarts(const std::u32string& text);

// position이 몇 번째 쪽인지(1부터). 나눔 줄은 앞 쪽에 셈
std::size_t PageOf(const std::u32string& text, std::size_t position);

// position에 넣을 쪽 나눔 글. 나눔 줄이 따로 한 줄이 되도록, 줄 처음이
// 아니면 앞에 줄바꿈을 넣고 뒤에는 늘 줄바꿈을 넣음
std::u32string PageBreakInsertion(const std::u32string& text,
                                  std::size_t position);

// 글자 수. 서식·정렬 표시, 쪽 나눔 줄, 줄바꿈은 세지 않음(내보낼 때 빠지는
// 글자이므로). 공백(빈칸, 탭)을 뺀 수를 함께 셈
struct CharCount {
  std::size_t with_spaces = 0;
  std::size_t without_spaces = 0;
};

CharCount CountChars(const std::u32string& text);

}  // namespace terdoc

#endif  // TERDOC_EDIT_TEXT_FORMAT_H_
