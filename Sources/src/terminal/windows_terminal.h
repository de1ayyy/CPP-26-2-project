// Windows 콘솔 입출력 (Win32 콘솔 API 사용)

#ifndef TERDOC_TERMINAL_WINDOWS_TERMINAL_H_
#define TERDOC_TERMINAL_WINDOWS_TERMINAL_H_

#ifdef _WIN32

#include <windows.h>

#include <string>

#include "terminal/terminal.h"

namespace terdoc {

class WindowsTerminal : public Terminal {
 public:
  // 키를 바로 읽는 입력 모드와 ANSI 시퀀스를 해석하는 출력 모드로 바꾸고,
  // 원래 화면을 보존하는 대체 화면으로 전환함.
  WindowsTerminal(HANDLE input, HANDLE output);
  // 객체가 사라질 때 콘솔 설정과 화면을 원래대로 되돌림 (RAII).
  ~WindowsTerminal() override;

  WindowsTerminal(const WindowsTerminal&) = delete;
  WindowsTerminal& operator=(const WindowsTerminal&) = delete;

  ScreenSize Size() const override;

 protected:
  bool ReadBytes(std::string& bytes, int timeout_ms) override;
  void WriteBytes(const std::string& bytes) override;

 private:
  // 키 입력 이벤트를 macOS, Linux 터미널과 같은 UTF-8 바이트로 바꿔 붙임
  void AppendKeyEvent(const KEY_EVENT_RECORD& event, std::string& bytes);

  HANDLE input_handle_;
  HANDLE output_handle_;
  DWORD original_input_mode_ = 0;
  DWORD original_output_mode_ = 0;
  UINT original_output_code_page_ = 0;
  wchar_t high_surrogate_ = 0;  // UTF-16 두 개로 들어오는 글자(그림 문자)의 앞부분
};

}  // namespace terdoc

#endif  // _WIN32

#endif  // TERDOC_TERMINAL_WINDOWS_TERMINAL_H_
