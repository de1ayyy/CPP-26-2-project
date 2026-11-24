// 터미널에서 읽은 바이트를 키로 바꿈.
// 방향키처럼 여러 바이트로 오는 키(ESC [ A)와 UTF-8 글자를 처리함.

#ifndef TERDOC_TERMINAL_KEY_DECODER_H_
#define TERDOC_TERMINAL_KEY_DECODER_H_

#include <string>
#include <vector>

#include "terminal/key.h"
#include "text/utf8.h"

namespace terdoc {

class KeyDecoder {
 public:
  // 바이트 하나를 넣고, 완성된 키가 있으면 keys 뒤에 붙임.
  void Feed(unsigned char byte, std::vector<Key>& keys);

  // 입력이 잠시 멈췄을 때 부름. ESC만 눌렸다면 Escape 키로 확정함.
  void Flush(std::vector<Key>& keys);

  // 아직 키로 확정하지 못한 바이트가 있으면 true
  bool HasPending() const;

 private:
  void FeedAscii(char32_t ch, std::vector<Key>& keys);
  void FeedEscape(unsigned char byte, std::vector<Key>& keys);
  // 수정키(Ctrl, Alt) 번호를 떼어 내고 키를 해석함
  static Key ParseEscape(const std::string& full);
  static Key ParsePlainEscape(const std::string& sequence);

  std::string escape_;  // 해석 중인 ESC 시퀀스 (ESC 바이트는 빼고 저장)
  bool in_escape_ = false;
  Utf8Decoder utf8_;
};

}  // namespace terdoc

#endif  // TERDOC_TERMINAL_KEY_DECODER_H_
