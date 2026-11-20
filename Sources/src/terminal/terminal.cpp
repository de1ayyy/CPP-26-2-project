#include "terminal/terminal.h"

namespace terdoc {
namespace {

// ESC 뒤에 나머지 바이트가 오기를 기다리는 시간. 이 안에 오지 않으면 ESC 키로 봄.
constexpr int kEscapeWaitMs = 30;

}  // namespace

bool Terminal::ReadKey(Key& key, int timeout_ms) {
  while (pending_keys_.empty()) {
    std::string bytes;
    const int wait_ms = decoder_.HasPending() ? kEscapeWaitMs : timeout_ms;
    if (!ReadBytes(bytes, wait_ms)) {
      if (!decoder_.HasPending()) return false;
      std::vector<Key> flushed;
      decoder_.Flush(flushed);
      pending_keys_.insert(pending_keys_.end(), flushed.begin(), flushed.end());
      continue;
    }
    std::vector<Key> keys;
    for (char c : bytes) decoder_.Feed(static_cast<unsigned char>(c), keys);
    pending_keys_.insert(pending_keys_.end(), keys.begin(), keys.end());
  }
  key = pending_keys_.front();
  pending_keys_.pop_front();
  return true;
}

void Terminal::Flush() {
  if (output_.empty()) return;
  WriteBytes(output_);
  output_.clear();
}

namespace ansi {

std::string MoveTo(int row, int col) {
  return "\x1b[" + std::to_string(row) + ";" + std::to_string(col) + "H";
}

}  // namespace ansi

}  // namespace terdoc
