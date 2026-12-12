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

TEST(TextFormat, ReadsParagraphAlignFromArrows) {
  using terdoc::Align;
  using terdoc::AlignOf;
  const std::u32string text = U"->제목<-\n->db-01->\n-> 조치\n-><-";
  // 가운데: 앞뒤 화살표가 가운데를 가리킴, 본문은 "제목"
  terdoc::LineAlign line = AlignOf(text, 0, 6);
  EXPECT_TRUE(line.align == Align::kCenter);
  EXPECT_EQ(line.content_begin, 2u);
  EXPECT_EQ(line.content_end, 4u);
  // 오른쪽: 둘 다 오른쪽을 가리킴
  EXPECT_TRUE(AlignOf(text, 7, 16).align == Align::kRight);
  // 앞에만 화살표가 있는 줄은 보통 글(왼쪽)
  line = AlignOf(text, 17, 22);
  EXPECT_TRUE(line.align == Align::kLeft);
  EXPECT_EQ(line.content_begin, 17u);
  EXPECT_EQ(line.content_end, 22u);
  // 본문이 빈 가운데 줄
  EXPECT_TRUE(AlignOf(text, 23, 27).align == Align::kCenter);
  EXPECT_TRUE(AlignOf(U"->", 0, 2).align == Align::kLeft);  // 표시가 겹침
  // 정렬 표시는 흐리게 보이는 표시 글자
  EXPECT_EQ(Describe(U"->a**b**<-"), std::string("mm.mmbmmmm"));
  EXPECT_TRUE(terdoc::NextAlign(Align::kRight) == Align::kLeft);
}

TEST(TextFormat, SetsParagraphAlignKeepingCursor) {
  using terdoc::Align;
  using terdoc::SetAlign;
  FormatEdit edit;
  // 둘째 줄 "원인"의 '인'(4) 앞에 커서: 가운데로 바꾸면 줄 앞뒤에 표시를 넣음
  EXPECT_TRUE(SetAlign(U"제목\n원인", 4, Align::kCenter, edit));
  EXPECT_EQ(edit.position, 3u);
  EXPECT_EQ(edit.length, 2u);
  EXPECT_TRUE(edit.text == U"->원인<-");
  EXPECT_EQ(edit.select_begin, 6u);  // 여전히 '인' 앞
  // 가운데에서 오른쪽으로: 끝 표시만 바뀜
  EXPECT_TRUE(SetAlign(U"->원인<-", 3, Align::kRight, edit));
  EXPECT_TRUE(edit.text == U"->원인->");
  EXPECT_EQ(edit.select_begin, 3u);
  // 오른쪽에서 왼쪽으로: 표시를 지움. 커서가 끝 표시 위면 본문 끝으로
  EXPECT_TRUE(SetAlign(U"->원인->", 5, Align::kLeft, edit));
  EXPECT_TRUE(edit.text == U"원인");
  EXPECT_TRUE(edit.removed);
  EXPECT_EQ(edit.select_begin, 2u);
  // 이미 그 정렬이면 바꿀 것이 없음
  EXPECT_FALSE(SetAlign(U"원인", 0, Align::kLeft, edit));
  EXPECT_FALSE(SetAlign(U"원인", 9, Align::kCenter, edit));  // 범위 밖
}

TEST(TextFormat, FindsPagesSplitByBreakLines) {
  using terdoc::IsPageBreak;
  using terdoc::PageOf;
  using terdoc::PageStarts;
  const std::u32string text = U"가\n--- 쪽 나눔 ---\n나\n--- 쪽 나눔 ---";
  EXPECT_TRUE(IsPageBreak(text, 2, 14));  // 나눔 줄은 12글자
  EXPECT_FALSE(IsPageBreak(text, 0, 1));
  // 나눔 줄 앞뒤에 글이 더 있으면 나눔 줄이 아님
  EXPECT_FALSE(IsPageBreak(U"--- 쪽 나눔 --- 끝", 0, 14));
  const std::vector<std::size_t> starts = PageStarts(text);
  EXPECT_EQ(starts.size(), 3u);  // 끝 나눔 줄 뒤에 빈 쪽이 하나 생김
  EXPECT_EQ(starts[1], 15u);
  EXPECT_EQ(starts[2], text.size());
  EXPECT_EQ(PageOf(text, 0), 1u);
  EXPECT_EQ(PageOf(text, 5), 1u);  // 나눔 줄은 앞 쪽
  EXPECT_EQ(PageOf(text, 15), 2u);
  EXPECT_EQ(PageOf(U"나눔 없음", 3), 1u);
  // 나눔 줄 전체가 흐리게 보이는 표시 글자
  EXPECT_EQ(Describe(U"a\n" + terdoc::kPageBreak).substr(0, 4),
            std::string("..mm"));
}

TEST(TextFormat, InsertsBreakOnItsOwnLine) {
  using terdoc::kPageBreak;
  using terdoc::PageBreakInsertion;
  EXPECT_TRUE(PageBreakInsertion(U"", 0) == kPageBreak + U"\n");
  EXPECT_TRUE(PageBreakInsertion(U"가\n나", 2) == kPageBreak + U"\n");
  // 줄 가운데나 끝이면 앞에 줄바꿈을 더해 나눔 줄을 따로 둠
  EXPECT_TRUE(PageBreakInsertion(U"가나", 1) == U"\n" + kPageBreak + U"\n");
  EXPECT_TRUE(PageBreakInsertion(U"가나", 2) == U"\n" + kPageBreak + U"\n");
}

TEST(TextFormat, CountsCharsWithoutMarks) {
  using terdoc::CountChars;
  EXPECT_EQ(CountChars(U"").with_spaces, 0u);
  // 줄바꿈은 세지 않고, 공백은 공백 뺀 수에서만 뺌
  const terdoc::CharCount plain = CountChars(U"디스크 부족\n\t재시작");
  EXPECT_EQ(plain.with_spaces, 10u);
  EXPECT_EQ(plain.without_spaces, 8u);
  // 굵게·밑줄·정렬 표시는 빼고 안쪽 글만 셈
  EXPECT_EQ(CountChars(U"**원인** __조치__").with_spaces, 5u);
  EXPECT_EQ(CountChars(U"->제목<-").with_spaces, 2u);
  // 쪽 나눔 줄은 통째로 빼고, 짝이 없는 표시는 보통 글자로 셈
  EXPECT_EQ(CountChars(U"가\n" + terdoc::kPageBreak + U"\n나").with_spaces,
            2u);
  EXPECT_EQ(CountChars(U"**a").with_spaces, 3u);
}
