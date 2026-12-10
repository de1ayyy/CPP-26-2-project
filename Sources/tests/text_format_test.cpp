// 글자 서식(굵게 **, 밑줄 __)의 짝 찾기와 켜기·끄기를 확인함.

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "edit/text_format.h"
#include "test_runner.h"

using terdoc::FormatEdit;
using terdoc::kBoldMark;
using terdoc::kUnderlineMark;
using terdoc::StyleMap;
using terdoc::ToggleFormat;

namespace {

// 글자마다 서식을 한 글자로 적음: 보통 '.', 표시 'm', 굵게 'b', 밑줄 'u',
// 굵게+밑줄 'B'
std::string Describe(const std::u32string& text) {
  std::string out;
  for (std::uint8_t style : StyleMap(text)) {
    if (style & terdoc::kStyleMark) {
      out += 'm';
    } else if ((style & terdoc::kStyleBold) &&
               (style & terdoc::kStyleUnderline)) {
      out += 'B';
    } else if (style & terdoc::kStyleBold) {
      out += 'b';
    } else if (style & terdoc::kStyleUnderline) {
      out += 'u';
    } else {
      out += '.';
    }
  }
  return out;
}

}  // namespace

TEST(TextFormat, MarksBoldAndUnderlinePairs) {
  EXPECT_EQ(Describe(U"a**굵게**b"), std::string(".mmbbmm."));
  EXPECT_EQ(Describe(U"__밑줄__"), std::string("mmuumm"));
  // 굵게 안에 밑줄
  EXPECT_EQ(Describe(U"**a__b__**"), std::string("mmbmmBmmmm"));
}

TEST(TextFormat, IgnoresUnpairedMarksAndLineBreaks) {
  EXPECT_EQ(Describe(U"2**3"), std::string("...."));  // 짝이 없음
  // 표시는 한 줄 안에서만 짝지음
  EXPECT_EQ(Describe(U"**a\nb**"), std::string("......."));
  // 셋째 표시는 짝이 없어 보통 글자
  EXPECT_EQ(Describe(U"**a**b**"), std::string("mmbmm..."));
  EXPECT_EQ(StyleMap(U"").size(), std::size_t{0});
}

TEST(TextFormat, TogglesFormatOnSelection) {
  FormatEdit edit;
  // 켜기: "장애 원인"에서 "원인"
  EXPECT_TRUE(ToggleFormat(U"장애 원인", 3, 5, kBoldMark, edit));
  EXPECT_FALSE(edit.removed);
  EXPECT_EQ(edit.position, std::size_t{3});
  EXPECT_EQ(edit.length, std::size_t{2});
  EXPECT_TRUE(edit.text == U"**원인**");
  EXPECT_EQ(edit.select_begin, std::size_t{5});
  EXPECT_EQ(edit.select_end, std::size_t{7});

  // 끄기: 표시 안쪽만 고름
  EXPECT_TRUE(ToggleFormat(U"장애 **원인**", 5, 7, kBoldMark, edit));
  EXPECT_TRUE(edit.removed);
  EXPECT_EQ(edit.position, std::size_t{3});
  EXPECT_EQ(edit.length, std::size_t{6});
  EXPECT_TRUE(edit.text == U"원인");
  EXPECT_EQ(edit.select_begin, std::size_t{3});
  EXPECT_EQ(edit.select_end, std::size_t{5});

  // 끄기: 표시까지 고름
  EXPECT_TRUE(ToggleFormat(U"__원인__", 0, 6, kUnderlineMark, edit));
  EXPECT_TRUE(edit.removed);
  EXPECT_TRUE(edit.text == U"원인");
  EXPECT_EQ(edit.select_end, std::size_t{2});
}

TEST(TextFormat, AddsOtherFormatAndRejectsBadSelections) {
  FormatEdit edit;
  // 굵은 글에 밑줄을 더하면 굵게는 그대로 두고 안쪽에 밑줄 표시를 넣음
  EXPECT_TRUE(ToggleFormat(U"**원인**", 2, 4, kUnderlineMark, edit));
  EXPECT_FALSE(edit.removed);
  EXPECT_TRUE(edit.text == U"__원인__");
  // 짝이 아닌 표시 사이(닫는 ** 뒤와 다음 여는 ** 앞)는 끄지 않고 켬
  EXPECT_TRUE(ToggleFormat(U"**a**b**c**", 5, 6, kBoldMark, edit));
  EXPECT_FALSE(edit.removed);
  EXPECT_FALSE(ToggleFormat(U"원인", 1, 1, kBoldMark, edit));  // 빈 선택
  EXPECT_FALSE(ToggleFormat(U"원\n인", 0, 3, kBoldMark, edit));  // 줄을 넘음
  EXPECT_FALSE(ToggleFormat(U"원인", 0, 5, kBoldMark, edit));  // 범위 밖
}
