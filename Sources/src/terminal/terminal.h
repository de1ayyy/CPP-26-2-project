// 운영체제마다 다른 터미널 입출력을 하나의 인터페이스로 묶음.
// 공통 동작(출력 모으기, 키 해석)은 이 부모 클래스에 두고, 운영체제별로 다른
// 부분(바이트 읽기와 쓰기, 화면 크기)만 자식 클래스가 재정의함.

#ifndef TERDOC_TERMINAL_TERMINAL_H_
#define TERDOC_TERMINAL_TERMINAL_H_

#include <deque>
#include <memory>
#include <string>
#include <vector>

#include "terminal/key.h"
#include "terminal/key_decoder.h"

namespace terdoc {

struct ScreenSize {
  int rows = 24;
  int cols = 80;
};

class Terminal {
 public:
  virtual ~Terminal() = default;

  // 화면의 줄 수와 칸 수
  virtual ScreenSize Size() const = 0;

  // 키 하나를 읽음. timeout_ms 동안 입력이 없으면 false를 반환함.
  bool ReadKey(Key& key, int timeout_ms);

  // 출력할 내용을 모아 둠. Flush를 불러야 한 번에 화면으로 나감.
  void Write(const std::string& text) { output_ += text; }
  void Flush();

 protected:
  // 입력된 바이트를 읽어 bytes 뒤에 붙임. timeout_ms 안에 입력이 없으면 false.
  virtual bool ReadBytes(std::string& bytes, int timeout_ms) = 0;
  // 바이트를 그대로 화면에 씀.
  virtual void WriteBytes(const std::string& bytes) = 0;

 private:
  std::string output_;
  KeyDecoder decoder_;
  std::deque<Key> pending_keys_;
};

// 운영체제에 맞는 터미널을 만듦. 터미널에서 실행하지 않았으면 nullptr를 반환함.
std::unique_ptr<Terminal> CreateTerminal();

// 화면 제어용 ANSI 이스케이프 시퀀스
namespace ansi {

std::string MoveTo(int row, int col);  // 1부터 세는 줄, 칸 위치로 커서 이동
inline const char* ClearScreen() { return "\x1b[2J"; }
inline const char* ClearLine() { return "\x1b[K"; }  // 커서부터 줄 끝까지 지움
inline const char* HideCursor() { return "\x1b[?25l"; }
inline const char* ShowCursor() { return "\x1b[?25h"; }
inline const char* Reverse() { return "\x1b[7m"; }  // 글자색과 배경색 바꾸기
inline const char* Reset() { return "\x1b[0m"; }

// 편집기가 쓰는 글자 속성 (SGR 1, 2, 4, 7)
constexpr int kBold = 1;
constexpr int kDim = 2;
constexpr int kUnderline = 4;
constexpr int kReverse = 8;

// SGR 매개변수("1;4" 같은 글)를 attr에 적용함. 0, 1, 2, 4, 7, 22, 24, 27만
// 알며, 모르는 번호가 있으면 false를 반환함.
bool ApplySgr(const std::string& params, int& attr);
// attr 속성을 켜는 SGR ("\x1b[1;4m"). attr이 0이면 빈 문자열
std::string Sgr(int attr);

}  // namespace ansi

}  // namespace terdoc

#endif  // TERDOC_TERMINAL_TERMINAL_H_
