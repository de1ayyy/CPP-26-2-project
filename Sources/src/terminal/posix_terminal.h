// macOS와 Linux의 터미널 입출력 (POSIX API 사용)

#ifndef TERDOC_TERMINAL_POSIX_TERMINAL_H_
#define TERDOC_TERMINAL_POSIX_TERMINAL_H_

#ifndef _WIN32

#include <termios.h>

#include <string>

#include "terminal/terminal.h"

namespace terdoc {

class PosixTerminal : public Terminal {
 public:
  // 키를 누르는 즉시 읽는 raw 모드로 바꾸고, 원래 화면을 보존하는 대체 화면으로 전환함.
  PosixTerminal();
  // 객체가 사라질 때 터미널 설정과 화면을 원래대로 되돌림 (RAII).
  ~PosixTerminal() override;

  // 터미널 설정을 두 번 되돌리는 일이 없도록 복사를 막음.
  PosixTerminal(const PosixTerminal&) = delete;
  PosixTerminal& operator=(const PosixTerminal&) = delete;

  ScreenSize Size() const override;

 protected:
  bool ReadBytes(std::string& bytes, int timeout_ms) override;
  void WriteBytes(const std::string& bytes) override;

 private:
  termios original_{};
  bool restored_needed_ = false;
};

}  // namespace terdoc

#endif  // _WIN32

#endif  // TERDOC_TERMINAL_POSIX_TERMINAL_H_
