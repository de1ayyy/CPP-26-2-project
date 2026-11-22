// 두벌식 한글 조합을 확인함.

#include <string>
#include <vector>

#include "input/hangul_composer.h"
#include "test_runner.h"
#include "text/utf8.h"

using terdoc::CodePoint;
using terdoc::DubeolsikJamo;
using terdoc::HangulComposer;

namespace {

// 키를 차례로 입력한 결과. '<'는 백스페이스로, 조합 중이 아니면 앞 글자를 지움.
std::string Type(const std::string& keys) {
  HangulComposer composer;
  std::vector<CodePoint> text;
  for (char key : keys) {
    if (key == '<') {
      if (!composer.Backspace() && !text.empty()) text.pop_back();
    } else {
      composer.Input(DubeolsikJamo(static_cast<CodePoint>(key)), text);
    }
  }
  composer.Commit(text);
  return terdoc::EncodeUtf8(text);
}

}  // namespace

TEST(HangulComposer, MapsDubeolsikKeys) {
  EXPECT_EQ(DubeolsikJamo(U'r'), U'ㄱ');
  EXPECT_EQ(DubeolsikJamo(U'k'), U'ㅏ');
  EXPECT_EQ(DubeolsikJamo(U'R'), U'ㄲ');  // Shift를 누르면 쌍자음
  EXPECT_EQ(DubeolsikJamo(U'P'), U'ㅖ');
  EXPECT_EQ(DubeolsikJamo(U'K'), U'ㅏ');  // 쌍자음이 없는 키는 Shift와 상관없음
  EXPECT_EQ(DubeolsikJamo(U'1'), U'\0');
}

TEST(HangulComposer, ComposesSyllables) {
  EXPECT_EQ(Type("rk"), std::string("가"));
  EXPECT_EQ(Type("rks"), std::string("간"));
  EXPECT_EQ(Type("gksrmf"), std::string("한글"));
  EXPECT_EQ(Type("dkssudgktpdy"), std::string("안녕하세요"));
}

TEST(HangulComposer, ComposesDoubleVowels) {
  EXPECT_EQ(Type("dhk"), std::string("와"));
  EXPECT_EQ(Type("dnjs"), std::string("원"));
  EXPECT_EQ(Type("dml"), std::string("의"));
}

TEST(HangulComposer, ComposesDoubleFinals) {
  EXPECT_EQ(Type("rkqt"), std::string("값"));
  EXPECT_EQ(Type("ekfr"), std::string("닭"));
  EXPECT_EQ(Type("dksg"), std::string("않"));
}

TEST(HangulComposer, MovesFinalToNextSyllable) {
  EXPECT_EQ(Type("rksk"), std::string("가나"));
  EXPECT_EQ(Type("ekfrl"), std::string("달기"));  // 겹받침은 뒤 자음만 옮김
  EXPECT_EQ(Type("rkqtl"), std::string("갑시"));
  EXPECT_EQ(Type("ekfrdl"), std::string("닭이"));  // ㅇ이 오면 받침은 그대로
}

TEST(HangulComposer, KeepsLoneJamo) {
  EXPECT_EQ(Type("rr"), std::string("ㄱㄱ"));
  EXPECT_EQ(Type("kk"), std::string("ㅏㅏ"));
  EXPECT_EQ(Type("rkE"), std::string("가ㄸ"));  // ㄸ는 받침이 될 수 없음
  EXPECT_EQ(Type("rkEk"), std::string("가따"));
}

TEST(HangulComposer, BackspaceRemovesOneJamo) {
  EXPECT_EQ(Type("rks<"), std::string("가"));
  EXPECT_EQ(Type("rks<<"), std::string("ㄱ"));
  EXPECT_EQ(Type("rks<<<"), std::string(""));
  EXPECT_EQ(Type("dhk<"), std::string("오"));
  EXPECT_EQ(Type("rkqt<"), std::string("갑"));
  EXPECT_EQ(Type("rksk<"), std::string("가ㄴ"));  // 받침 이동 뒤에는 새 글자만 지움
  EXPECT_EQ(Type("rksk<<<"), std::string(""));
}

TEST(HangulComposer, ReportsComposingState) {
  HangulComposer composer;
  std::vector<CodePoint> committed;
  EXPECT_FALSE(composer.IsComposing());
  EXPECT_FALSE(composer.Backspace());
  composer.Input(U'ㄱ', committed);
  composer.Input(U'ㅏ', committed);
  EXPECT_TRUE(composer.IsComposing());
  EXPECT_EQ(composer.Composing(), U'가');
  EXPECT_TRUE(committed.empty());
  composer.Commit(committed);
  EXPECT_EQ(committed, std::vector<CodePoint>{U'가'});
  EXPECT_FALSE(composer.IsComposing());
}
