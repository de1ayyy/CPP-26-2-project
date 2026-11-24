// 키보드에서 누른 키 하나를 나타냄.

#ifndef TERDOC_TERMINAL_KEY_H_
#define TERDOC_TERMINAL_KEY_H_

#include <ostream>

#include "text/utf8.h"

namespace terdoc {

enum class KeyType {
  kChar,       // 글자 (영문, 숫자, 기호, 운영체제 입력기가 보낸 완성 한글)
  kCtrl,       // Ctrl과 함께 누른 영문자 (예: Ctrl+S)
  kEnter,
  kTab,
  kBackspace,
  kDelete,
  kEscape,
  kUp,
  kDown,
  kLeft,
  kRight,
  kHome,
  kEnd,
  kPageUp,
  kPageDown,
  kUnknown,    // 해석하지 못한 키
};

struct Key {
  KeyType type = KeyType::kUnknown;
  CodePoint ch = 0;  // kChar는 입력한 글자, kCtrl은 함께 누른 대문자 ('A'~'Z')
  // 방향키, Home, End를 Ctrl(또는 Alt, Option)과 함께 눌렀으면 true.
  // 단어 단위 이동과 문서 처음·끝 이동에 씀.
  bool ctrl = false;
  // 방향키, Home, End를 Shift와 함께 눌렀으면 true. 블록 선택에 씀.
  bool shift = false;

  static Key Char(CodePoint ch) { return {KeyType::kChar, ch}; }
  static Key Ctrl(char letter) { return {KeyType::kCtrl, CodePoint(letter)}; }
  static Key Of(KeyType type) { return {type, 0}; }
  // Ctrl과 함께 누른 특수 키 (예: Ctrl+Left)
  static Key CtrlOf(KeyType type) { return {type, 0, true}; }
  // Shift와 함께 누른 특수 키 (예: Shift+Right)
  static Key ShiftOf(KeyType type) { return {type, 0, false, true}; }

  // 두 키가 같은지 비교하는 연산자와 출력 연산자를 프렌드 함수로 중복 정의함.
  friend bool operator==(const Key& a, const Key& b) {
    return a.type == b.type && a.ch == b.ch && a.ctrl == b.ctrl &&
           a.shift == b.shift;
  }
  friend bool operator!=(const Key& a, const Key& b) { return !(a == b); }
  friend std::ostream& operator<<(std::ostream& out, const Key& key);
};

// 키 종류의 이름 (예: "Enter", "Up")
const char* KeyTypeName(KeyType type);

}  // namespace terdoc

#endif  // TERDOC_TERMINAL_KEY_H_
