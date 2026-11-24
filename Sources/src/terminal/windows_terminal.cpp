#ifdef _WIN32

#include "terminal/windows_terminal.h"

#include <memory>
#include <string>

#include "text/utf8.h"

// 오래된 MinGW 헤더에는 없는 값
#ifndef ENABLE_VIRTUAL_TERMINAL_PROCESSING
#define ENABLE_VIRTUAL_TERMINAL_PROCESSING 0x0004
#endif

namespace terdoc {
namespace {

// 글자가 없는 특수 키를 macOS, Linux 터미널이 보내는 ESC 시퀀스와 같게 바꿈.
// 그래서 키 해석(KeyDecoder)은 세 운영체제에서 같은 코드를 씀.
// 수정키를 함께 눌렀으면 xterm처럼 "ESC [ 1 ; 번호 C" 꼴로 만듦.
std::string SequenceFor(WORD virtual_key, DWORD control_state) {
  char letter = 0;              // ESC [ 뒤의 글자로 끝나는 키
  const char* tilde = nullptr;  // ESC [ 수 ~ 로 끝나는 키
  switch (virtual_key) {
    case VK_UP: letter = 'A'; break;
    case VK_DOWN: letter = 'B'; break;
    case VK_RIGHT: letter = 'C'; break;
    case VK_LEFT: letter = 'D'; break;
    case VK_HOME: letter = 'H'; break;
    case VK_END: letter = 'F'; break;
    case VK_DELETE: tilde = "3"; break;
    case VK_PRIOR: tilde = "5"; break;
    case VK_NEXT: tilde = "6"; break;
    default: return "";
  }
  int modifier = 1;
  if (control_state & SHIFT_PRESSED) modifier += 1;
  if (control_state & (LEFT_ALT_PRESSED | RIGHT_ALT_PRESSED)) modifier += 2;
  if (control_state & (LEFT_CTRL_PRESSED | RIGHT_CTRL_PRESSED)) modifier += 4;

  const std::string suffix =
      modifier == 1 ? "" : ";" + std::to_string(modifier);
  if (tilde != nullptr) return std::string("\x1b[") + tilde + suffix + "~";
  if (modifier == 1) return std::string("\x1b[") + letter;
  return "\x1b[1" + suffix + letter;
}

}  // namespace

WindowsTerminal::WindowsTerminal(HANDLE input, HANDLE output)
    : input_handle_(input), output_handle_(output) {
  GetConsoleMode(input_handle_, &original_input_mode_);
  GetConsoleMode(output_handle_, &original_output_mode_);
  original_output_code_page_ = GetConsoleOutputCP();

  // 줄 단위 입력, 입력 글자 표시, Ctrl+C 처리를 끄고 키를 바로 읽음
  SetConsoleMode(input_handle_, ENABLE_WINDOW_INPUT);
  // 커서 이동, 지우기 같은 ANSI 이스케이프 시퀀스를 콘솔이 해석하도록 켬
  SetConsoleMode(output_handle_, original_output_mode_ |
                                     ENABLE_PROCESSED_OUTPUT |
                                     ENABLE_VIRTUAL_TERMINAL_PROCESSING);
  SetConsoleOutputCP(CP_UTF8);
  WriteBytes("\x1b[?1049h");  // 대체 화면으로 전환
}

WindowsTerminal::~WindowsTerminal() {
  Flush();
  WriteBytes(std::string(ansi::Reset()) + ansi::ShowCursor() + "\x1b[?1049l");
  SetConsoleMode(input_handle_, original_input_mode_);
  SetConsoleMode(output_handle_, original_output_mode_);
  SetConsoleOutputCP(original_output_code_page_);
}

ScreenSize WindowsTerminal::Size() const {
  ScreenSize size;
  CONSOLE_SCREEN_BUFFER_INFO info;
  if (GetConsoleScreenBufferInfo(output_handle_, &info)) {
    size.rows = info.srWindow.Bottom - info.srWindow.Top + 1;
    size.cols = info.srWindow.Right - info.srWindow.Left + 1;
  }
  return size;
}

bool WindowsTerminal::ReadBytes(std::string& bytes, int timeout_ms) {
  const DWORD timeout =
      timeout_ms < 0 ? INFINITE : static_cast<DWORD>(timeout_ms);
  const DWORD wait = WaitForSingleObject(input_handle_, timeout);
  if (wait != WAIT_OBJECT_0) return false;

  INPUT_RECORD records[64];
  DWORD count = 0;
  if (!ReadConsoleInputW(input_handle_, records, 64, &count)) return false;
  for (DWORD i = 0; i < count; ++i) {
    if (records[i].EventType == KEY_EVENT) {
      AppendKeyEvent(records[i].Event.KeyEvent, bytes);
    }
  }
  return !bytes.empty();  // 마우스, 창 크기 같은 다른 이벤트만 있었으면 false
}

void WindowsTerminal::AppendKeyEvent(const KEY_EVENT_RECORD& event,
                                     std::string& bytes) {
  if (!event.bKeyDown) return;
  const wchar_t ch = event.uChar.UnicodeChar;
  const WORD repeat = event.wRepeatCount > 0 ? event.wRepeatCount : 1;
  for (WORD n = 0; n < repeat; ++n) {
    if (ch == 0) {
      bytes += SequenceFor(event.wVirtualKeyCode, event.dwControlKeyState);
      continue;
    }
    if (ch >= 0xD800 && ch <= 0xDBFF) {  // UTF-16 앞부분: 뒷부분을 기다림
      high_surrogate_ = ch;
      continue;
    }
    CodePoint code_point = ch;
    if (ch >= 0xDC00 && ch <= 0xDFFF) {
      if (high_surrogate_ == 0) continue;
      code_point = 0x10000 + ((static_cast<CodePoint>(high_surrogate_) - 0xD800)
                              << 10) +
                   (ch - 0xDC00);
      high_surrogate_ = 0;
    }
    AppendUtf8(code_point, bytes);
  }
}

void WindowsTerminal::WriteBytes(const std::string& bytes) {
  if (bytes.empty()) return;
  // UTF-8을 UTF-16으로 바꿔 콘솔에 씀
  const int length = MultiByteToWideChar(CP_UTF8, 0, bytes.data(),
                                         static_cast<int>(bytes.size()),
                                         nullptr, 0);
  if (length <= 0) return;
  std::wstring wide(static_cast<std::size_t>(length), L'\0');
  MultiByteToWideChar(CP_UTF8, 0, bytes.data(), static_cast<int>(bytes.size()),
                      &wide[0], length);
  DWORD written_total = 0;
  while (written_total < static_cast<DWORD>(length)) {
    DWORD written = 0;
    if (!WriteConsoleW(output_handle_, wide.data() + written_total,
                       static_cast<DWORD>(length) - written_total, &written,
                       nullptr) ||
        written == 0) {
      return;
    }
    written_total += written;
  }
}

std::unique_ptr<Terminal> CreateTerminal() {
  HANDLE input = GetStdHandle(STD_INPUT_HANDLE);
  HANDLE output = GetStdHandle(STD_OUTPUT_HANDLE);
  DWORD mode = 0;
  // 콘솔이 아니면(파이프, mintty 등) 키를 바로 읽을 수 없음
  if (!GetConsoleMode(input, &mode) || !GetConsoleMode(output, &mode)) {
    return nullptr;
  }
  return std::make_unique<WindowsTerminal>(input, output);
}

}  // namespace terdoc

#endif  // _WIN32
