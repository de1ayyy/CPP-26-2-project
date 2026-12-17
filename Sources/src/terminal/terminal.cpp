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

bool ApplySgr(const std::string& params, int& attr) {
  std::size_t start = 0;
  while (start <= params.size()) {
    std::size_t end = params.find(';', start);
    if (end == std::string::npos) end = params.size();
    const std::string number = params.substr(start, end - start);
    if (number.empty() || number == "0") {
      attr = 0;
    } else if (number == "1") {
      attr |= kBold;
    } else if (number == "2") {
      attr |= kDim;
    } else if (number == "4") {
      attr |= kUnderline;
    } else if (number == "7") {
      attr |= kReverse;
    } else if (number == "22") {
      attr &= ~(kBold | kDim);
    } else if (number == "24") {
      attr &= ~kUnderline;
    } else if (number == "27") {
      attr &= ~kReverse;
    } else {
      return false;
    }
    start = end + 1;
  }
  return true;
}

std::string Sgr(int attr) {
  if (attr == 0) return "";
  std::string params;
  const int bits[] = {kBold, kDim, kUnderline, kReverse};
  const char* codes[] = {"1", "2", "4", "7"};
  for (int i = 0; i < 4; ++i) {
    if ((attr & bits[i]) == 0) continue;
    if (!params.empty()) params += ';';
    params += codes[i];
  }
  return "\x1b[" + params + "m";
}

}  // namespace ansi

}  // namespace terdoc
