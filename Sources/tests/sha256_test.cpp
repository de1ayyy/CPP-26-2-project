// SHA-256을 표준 테스트 벡터(FIPS 180-2 부록, NIST 예제)로 확인함.

#include <string>

#include "file/sha256.h"
#include "test_runner.h"

using terdoc::Sha256;
using terdoc::Sha256Of;
using terdoc::ToHex;

TEST(Sha256, MatchesStandardVectors) {
  EXPECT_EQ(ToHex(Sha256Of("")),
            std::string("e3b0c44298fc1c149afbf4c8996fb924"
                        "27ae41e4649b934ca495991b7852b855"));
  EXPECT_EQ(ToHex(Sha256Of("abc")),
            std::string("ba7816bf8f01cfea414140de5dae2223"
                        "b00361a396177a9cb410ff61f20015ad"));
  // 448비트(56바이트): 길이를 붙이면 블록이 하나 더 생기는 경우
  EXPECT_EQ(ToHex(Sha256Of(
                "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq")),
            std::string("248d6a61d20638b8e5c026930c3e6039"
                        "a33ce45964ff2167f6ecedd419db06c1"));
  // 896비트(112바이트)
  EXPECT_EQ(ToHex(Sha256Of("abcdefghbcdefghicdefghijdefghijkefghijklfghijklm"
                           "ghijklmnhijklmnoijklmnopjklmnopqklmnopqrlmnopqrs"
                           "mnopqrstnopqrstu")),
            std::string("cf5b16a778af8380036ce59e7b049237"
                        "0b249b11e8f07a51afac45037afee9d1"));
}

TEST(Sha256, HashesInPiecesLikeWhole) {
  // "a" 백만 개를 1000바이트씩 나눠 넣음 (FIPS 180-2 부록 B.3)
  Sha256 hash;
  const std::string piece(1000, 'a');
  for (int i = 0; i < 1000; ++i) hash.Update(piece);
  EXPECT_EQ(ToHex(hash.Finish()),
            std::string("cdc76e5c9914fb9281a1c7e284d73e67"
                        "f1809a48a497200e046d39ccc7112cd0"));
  // 블록 경계에 걸치게 나눠 넣어도 한 번에 넣은 것과 같음
  const std::string text = "터독터독 장애 보고서 버전 저장 확인용 문장입니다."
                           " 64바이트 블록 경계를 넘도록 조금 더 길게 씀.";
  for (std::size_t cut : {1u, 63u, 64u, 65u}) {
    Sha256 split;
    split.Update(text.substr(0, cut));
    split.Update(text.substr(cut));
    EXPECT_EQ(ToHex(split.Finish()), ToHex(Sha256Of(text)));
  }
  // Finish 뒤에는 처음 상태로 돌아가 다시 쓸 수 있음
  hash.Update("abc");
  EXPECT_EQ(ToHex(hash.Finish()), ToHex(Sha256Of("abc")));
}
