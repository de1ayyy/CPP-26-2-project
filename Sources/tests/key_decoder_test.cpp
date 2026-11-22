// 터미널에서 들어온 바이트를 키로 올바르게 바꾸는지 확인함.

#include <string>
#include <vector>

#include "terminal/key_decoder.h"
#include "test_runner.h"

using terdoc::Key;
using terdoc::KeyDecoder;
using terdoc::KeyType;
using Keys = std::vector<Key>;

namespace {

Keys Decode(const std::string& bytes) {
  KeyDecoder decoder;
  Keys keys;
  for (char c : bytes) decoder.Feed(static_cast<unsigned char>(c), keys);
  decoder.Flush(keys);
  return keys;
}

}  // namespace

TEST(KeyDecoder, PrintableAscii) {
  EXPECT_EQ(Decode("a1 "), (Keys{Key::Char(U'a'), Key::Char(U'1'),
                                 Key::Char(U' ')}));
}

TEST(KeyDecoder, HangulFromOperatingSystemInputMethod) {
  EXPECT_EQ(Decode("한"), Keys{Key::Char(U'한')});
}

TEST(KeyDecoder, EnterTabAndBackspace) {
  EXPECT_EQ(Decode("\r\t\x7F"),
            (Keys{Key::Of(KeyType::kEnter), Key::Of(KeyType::kTab),
                  Key::Of(KeyType::kBackspace)}));
}

TEST(KeyDecoder, ControlKeys) {
  EXPECT_EQ(Decode("\x13\x11"), (Keys{Key::Ctrl('S'), Key::Ctrl('Q')}));
}

TEST(KeyDecoder, ArrowKeys) {
  EXPECT_EQ(Decode("\x1b[A\x1b[B\x1b[C\x1b[D"),
            (Keys{Key::Of(KeyType::kUp), Key::Of(KeyType::kDown),
                  Key::Of(KeyType::kRight), Key::Of(KeyType::kLeft)}));
  EXPECT_EQ(Decode("\x1bOA"), Keys{Key::Of(KeyType::kUp)});
}

TEST(KeyDecoder, NavigationKeys) {
  EXPECT_EQ(Decode("\x1b[H\x1b[F\x1b[3~\x1b[5~\x1b[6~"),
            (Keys{Key::Of(KeyType::kHome), Key::Of(KeyType::kEnd),
                  Key::Of(KeyType::kDelete), Key::Of(KeyType::kPageUp),
                  Key::Of(KeyType::kPageDown)}));
}

TEST(KeyDecoder, LoneEscapeWaitsForFlush) {
  KeyDecoder decoder;
  Keys keys;
  decoder.Feed(0x1B, keys);
  EXPECT_TRUE(keys.empty());
  EXPECT_TRUE(decoder.HasPending());
  decoder.Flush(keys);
  EXPECT_EQ(keys, Keys{Key::Of(KeyType::kEscape)});
  EXPECT_FALSE(decoder.HasPending());
}

TEST(KeyDecoder, EscapeFollowedByLetter) {
  EXPECT_EQ(Decode("\x1bx"),
            (Keys{Key::Of(KeyType::kEscape), Key::Char(U'x')}));
}

TEST(KeyDecoder, UnknownSequenceBecomesOneKey) {
  // Ctrl+오른쪽 화살표 (ESC [ 1 ; 5 C)는 아직 쓰지 않으므로 Unknown 하나가 됨
  EXPECT_EQ(Decode("\x1b[1;5Cz"),
            (Keys{Key::Of(KeyType::kUnknown), Key::Char(U'z')}));
}

TEST(KeyDecoder, BytesSplitAcrossReads) {
  KeyDecoder decoder;
  Keys keys;
  decoder.Feed(0x1B, keys);
  decoder.Feed('[', keys);
  EXPECT_TRUE(keys.empty());
  decoder.Feed('A', keys);
  EXPECT_EQ(keys, Keys{Key::Of(KeyType::kUp)});
}
