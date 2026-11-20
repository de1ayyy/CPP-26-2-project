#ifndef _WIN32

#include "terminal/posix_terminal.h"

#include <poll.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include <cerrno>

namespace terdoc {
namespace {

constexpr int kInput = STDIN_FILENO;
constexpr int kOutput = STDOUT_FILENO;

}  // namespace

PosixTerminal::PosixTerminal() {
  if (tcgetattr(kInput, &original_) == 0) {
    termios raw = original_;
    raw.c_iflag &= ~(BRKINT | ICRNL | INPCK | ISTRIP | IXON);  // Ctrl+S/Q 흐름 제어 끔
    raw.c_oflag &= ~(OPOST);                                   // 출력 변환 끔
    raw.c_cflag |= CS8;
    raw.c_lflag &= ~(ECHO | ICANON | IEXTEN | ISIG);  // 입력을 화면에 보이지 않고 즉시 읽음
    raw.c_cc[VMIN] = 0;
    raw.c_cc[VTIME] = 0;
    restored_needed_ = tcsetattr(kInput, TCSAFLUSH, &raw) == 0;
  }
  WriteBytes("\x1b[?1049h");  // 대체 화면으로 전환
}

PosixTerminal::~PosixTerminal() {
  Flush();
  WriteBytes(std::string(ansi::Reset()) + ansi::ShowCursor() + "\x1b[?1049l");
  if (restored_needed_) tcsetattr(kInput, TCSAFLUSH, &original_);
}

ScreenSize PosixTerminal::Size() const {
  ScreenSize size;
  winsize window{};
  if (ioctl(kOutput, TIOCGWINSZ, &window) == 0 && window.ws_row > 0 &&
      window.ws_col > 0) {
    size.rows = window.ws_row;
    size.cols = window.ws_col;
  }
  return size;
}

bool PosixTerminal::ReadBytes(std::string& bytes, int timeout_ms) {
  pollfd input{kInput, POLLIN, 0};
  const int ready = poll(&input, 1, timeout_ms);
  if (ready <= 0) return false;  // 시간 초과, 또는 창 크기 변경 같은 신호로 깨어남

  char buffer[256];
  const ssize_t count = read(kInput, buffer, sizeof(buffer));
  if (count <= 0) return false;
  bytes.append(buffer, static_cast<std::size_t>(count));
  return true;
}

void PosixTerminal::WriteBytes(const std::string& bytes) {
  std::size_t written = 0;
  while (written < bytes.size()) {
    const ssize_t count =
        write(kOutput, bytes.data() + written, bytes.size() - written);
    if (count < 0) {
      if (errno == EINTR) continue;
      return;
    }
    written += static_cast<std::size_t>(count);
  }
}

std::unique_ptr<Terminal> CreateTerminal() {
  if (!isatty(kInput) || !isatty(kOutput)) return nullptr;
  return std::make_unique<PosixTerminal>();
}

}  // namespace terdoc

#endif  // _WIN32
