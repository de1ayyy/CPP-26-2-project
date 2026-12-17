// UTF-8 해석과 화면 폭 계산을 확인함.

#include <string>
#include <vector>

#include "test_runner.h"
#include "text/utf8.h"

using terdoc::CodePoint;
using terdoc::DecodeUtf8;
using terdoc::DisplayWidth;
using terdoc::EncodeUtf8;
using terdoc::kReplacementChar;
using CodePoints = std::vector<CodePoint>;

TEST(Utf8, DecodesAscii) {
  EXPECT_EQ(DecodeUtf8("ab"), (CodePoints{U'a', U'b'}));
  EXPECT_EQ(DecodeUtf8(""), CodePoints{});
}

TEST(Utf8, DecodesHangulAndEmoji) {
  EXPECT_EQ(DecodeUtf8("한글"), (CodePoints{0xD55C, 0xAE00}));
  EXPECT_EQ(DecodeUtf8("\xF0\x9F\x98\x80"), CodePoints{0x1F600});
}

TEST(Utf8, ReplacesBrokenBytes) {
  EXPECT_EQ(DecodeUtf8("\xFF"), CodePoints{kReplacementChar});
  // "한"(ED 95 9C)의 마지막 바이트가 빠짐
  EXPECT_EQ(DecodeUtf8("\xED\x95"), CodePoints{kReplacementChar});
  EXPECT_EQ(DecodeUtf8("\xED\x95" "A"), (CodePoints{kReplacementChar, U'A'}));
}

TEST(Utf8, RejectsOverlongAndSurrogates) {
  EXPECT_EQ(DecodeUtf8("\xC0\xAF"), CodePoints{kReplacementChar});
  EXPECT_EQ(DecodeUtf8("\xED\xA0\x80"), CodePoints{kReplacementChar});
}

TEST(Utf8, DecodesBytesFedOneByOne) {
  terdoc::Utf8Decoder decoder;
  CodePoints out;
  const std::string text = "가a";
  for (char c : text) decoder.Feed(static_cast<unsigned char>(c), out);
  EXPECT_EQ(out, (CodePoints{0xAC00, U'a'}));
  EXPECT_FALSE(decoder.HasPending());
}

TEST(Utf8, EncodesBackToSameText) {
  const std::string text = "터독터독 ter.doc \xF0\x9F\x98\x80";
  EXPECT_EQ(EncodeUtf8(DecodeUtf8(text)), text);
}

TEST(DisplayWidth, AsciiIsOneColumn) {
  EXPECT_EQ(DisplayWidth(U'a'), 1);
  EXPECT_EQ(DisplayWidth(U' '), 1);
}

TEST(DisplayWidth, HangulIsTwoColumns) {
  EXPECT_EQ(DisplayWidth(U'가'), 2);
  EXPECT_EQ(DisplayWidth(U'힣'), 2);
  EXPECT_EQ(DisplayWidth(U'ㄱ'), 2);  // 한글 호환 자모
  EXPECT_EQ(DisplayWidth(U'ㅏ'), 2);
}

TEST(DisplayWidth, CombiningAndControlAreZero) {
  EXPECT_EQ(DisplayWidth(static_cast<CodePoint>(0x0301)), 0);  // 결합 기호
  EXPECT_EQ(DisplayWidth(static_cast<CodePoint>(0x1161)), 0);  // 자모 중성 ㅏ
  EXPECT_EQ(DisplayWidth(U'\n'), 0);
}

TEST(DisplayWidth, CountsWholeString) {
  EXPECT_EQ(DisplayWidth(std::string("한글abc")), 7);
  EXPECT_EQ(DisplayWidth(std::string("ter.doc 터독터독")), 16);
  EXPECT_EQ(DisplayWidth(std::string("")), 0);
}

TEST(Utf8, DecodesTextFromOffsetLikeVector) {
  // 4,000글자마다 옮기는 경계를 넘는 긴 글과 깨진 바이트도 같은지 봄
  std::string long_text;
  for (int i = 0; i < 3000; ++i) long_text += "가a";
  const std::vector<std::string> texts = {
      "", "ab", "TERDOC 1\n한글", "\xED\x95" "A", "\xFF\xC0\xAF가", long_text,
      long_text + "\xED\x95"};
  for (const std::string& text : texts) {
    for (std::size_t offset : {std::size_t(0), std::size_t(1),
                               std::size_t(9)}) {
      const std::string rest = offset < text.size() ? text.substr(offset) : "";
      const CodePoints expected = DecodeUtf8(rest);
      EXPECT_TRUE(terdoc::DecodeUtf8Text(text, offset) ==
                  std::u32string(expected.begin(), expected.end()));
    }
  }
}
