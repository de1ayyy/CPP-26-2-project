#include "terminal/key_decoder.h"

namespace terdoc {
namespace {

constexpr unsigned char kEsc = 0x1B;

// ESC [ 1 ; 수 C 처럼 수정키 번호가 붙은 시퀀스에서 번호를 떼어 냄.
// 번호는 1 + (Shift 1, Alt 2, Ctrl 4)의 합이며, 없으면 1을 반환함.
// 예: "[1;5C" → 5와 "[C", "[3;5~" → 5와 "[3~"
int SplitModifier(const std::string& sequence, std::string& base) {
  base = sequence;
  const std::size_t semicolon = sequence.find(';');
  if (sequence.empty() || sequence[0] != '[' ||
      semicolon == std::string::npos || semicolon + 2 >= sequence.size()) {
    return 1;
  }
  const std::string number =
      sequence.substr(semicolon + 1, sequence.size() - semicolon - 2);
  if (number.empty() || number.size() > 2 ||
      number.find_first_not_of("0123456789") != std::string::npos) {
    return 1;
  }
  const char final_byte = sequence.back();
  const std::string head = sequence.substr(1, semicolon - 1);
  // 글자로 끝나는 키(방향키, Home, End)는 앞 번호 1을 빼고, ~로 끝나는 키는 남김
  base = final_byte == '~' ? "[" + head + "~"
                           : std::string("[") + final_byte;
  return std::stoi(number);
}

}  // namespace

const char* KeyTypeName(KeyType type) {
  switch (type) {
    case KeyType::kChar: return "Char";
    case KeyType::kCtrl: return "Ctrl";
    case KeyType::kEnter: return "Enter";
    case KeyType::kTab: return "Tab";
    case KeyType::kBackspace: return "Backspace";
    case KeyType::kDelete: return "Delete";
    case KeyType::kEscape: return "Escape";
    case KeyType::kUp: return "Up";
    case KeyType::kDown: return "Down";
    case KeyType::kLeft: return "Left";
    case KeyType::kRight: return "Right";
    case KeyType::kHome: return "Home";
    case KeyType::kEnd: return "End";
    case KeyType::kPageUp: return "PageUp";
    case KeyType::kPageDown: return "PageDown";
    case KeyType::kUnknown: return "Unknown";
  }
  return "Unknown";
}

std::ostream& operator<<(std::ostream& out, const Key& key) {
  if (key.type == KeyType::kCtrl) {
    return out << "Ctrl+" << static_cast<char>(key.ch);
  }
  if (key.ctrl) out << "Ctrl+";
  if (key.shift) out << "Shift+";
  out << KeyTypeName(key.type);
  if (key.type == KeyType::kChar) {
    std::string text;
    AppendUtf8(key.ch, text);
    out << "('" << text << "')";
  }
  return out;
}

void KeyDecoder::Feed(unsigned char byte, std::vector<Key>& keys) {
  if (in_escape_) {
    FeedEscape(byte, keys);
    return;
  }
  if (byte == kEsc && !utf8_.HasPending()) {
    in_escape_ = true;
    escape_.clear();
    return;
  }
  std::vector<CodePoint> code_points;
  utf8_.Feed(byte, code_points);
  for (CodePoint ch : code_points) {
    if (ch < 0x80) {
      FeedAscii(ch, keys);
    } else {
      keys.push_back(Key::Char(ch));
    }
  }
}

void KeyDecoder::FeedAscii(char32_t ch, std::vector<Key>& keys) {
  if (ch == '\r' || ch == '\n') {
    keys.push_back(Key::Of(KeyType::kEnter));
  } else if (ch == '\t') {
    keys.push_back(Key::Of(KeyType::kTab));
  } else if (ch == 0x7F || ch == 0x08) {
    keys.push_back(Key::Of(KeyType::kBackspace));
  } else if (ch == kEsc) {  // 깨진 UTF-8 뒤에 바로 온 ESC
    in_escape_ = true;
    escape_.clear();
  } else if (ch >= 1 && ch <= 26) {  // Ctrl+A(1) ~ Ctrl+Z(26)
    keys.push_back(Key::Ctrl(static_cast<char>('A' + ch - 1)));
  } else if (ch >= 0x20) {
    keys.push_back(Key::Char(ch));
  } else {
    keys.push_back(Key::Of(KeyType::kUnknown));
  }
}

void KeyDecoder::FeedEscape(unsigned char byte, std::vector<Key>& keys) {
  if (escape_.empty()) {
    if (byte == '[' || byte == 'O') {  // CSI(ESC [) 또는 SS3(ESC O) 시퀀스의 시작
      escape_ += static_cast<char>(byte);
      return;
    }
    in_escape_ = false;
    // macOS 터미널은 Option+왼쪽/오른쪽을 ESC b / ESC f로 보냄 (단어 이동)
    if (byte == 'b' || byte == 'f') {
      keys.push_back(
          Key::CtrlOf(byte == 'b' ? KeyType::kLeft : KeyType::kRight));
      return;
    }
    // ESC 뒤에 다른 키가 바로 옴: ESC는 따로 누른 것으로 보고 지금 바이트를 다시 처리함
    keys.push_back(Key::Of(KeyType::kEscape));
    Feed(byte, keys);
    return;
  }

  escape_ += static_cast<char>(byte);
  const bool ss3 = escape_[0] == 'O';
  // CSI는 0x40~0x7E 바이트가 오면 끝나고, SS3는 글자 하나로 끝남.
  const bool finished = ss3 || (byte >= 0x40 && byte <= 0x7E);
  if (finished || escape_.size() > 16) {
    in_escape_ = false;
    keys.push_back(ParseEscape(escape_));
    escape_.clear();
  }
}

Key KeyDecoder::ParseEscape(const std::string& full) {
  std::string sequence;
  const int modifier = SplitModifier(full, sequence) - 1;
  Key key = ParsePlainEscape(sequence);
  if (key.type == KeyType::kUnknown) return key;
  // Alt와 Ctrl은 같은 뜻으로 받음 (터미널마다 가로채는 키가 다름)
  key.ctrl = (modifier & (2 | 4)) != 0;
  key.shift = (modifier & 1) != 0;
  return key;
}

Key KeyDecoder::ParsePlainEscape(const std::string& sequence) {
  if (sequence == "[A" || sequence == "OA") return Key::Of(KeyType::kUp);
  if (sequence == "[B" || sequence == "OB") return Key::Of(KeyType::kDown);
  if (sequence == "[C" || sequence == "OC") return Key::Of(KeyType::kRight);
  if (sequence == "[D" || sequence == "OD") return Key::Of(KeyType::kLeft);
  if (sequence == "[H" || sequence == "OH" || sequence == "[1~" ||
      sequence == "[7~") {
    return Key::Of(KeyType::kHome);
  }
  if (sequence == "[F" || sequence == "OF" || sequence == "[4~" ||
      sequence == "[8~") {
    return Key::Of(KeyType::kEnd);
  }
  if (sequence == "[3~") return Key::Of(KeyType::kDelete);
  if (sequence == "[5~") return Key::Of(KeyType::kPageUp);
  if (sequence == "[6~") return Key::Of(KeyType::kPageDown);
  return Key::Of(KeyType::kUnknown);
}

void KeyDecoder::Flush(std::vector<Key>& keys) {
  if (!in_escape_) return;
  in_escape_ = false;
  // ESC만 눌렸으면 Escape, 시퀀스가 중간에 끊겼으면 해석하지 못한 키로 처리함
  keys.push_back(
      Key::Of(escape_.empty() ? KeyType::kEscape : KeyType::kUnknown));
  escape_.clear();
}

bool KeyDecoder::HasPending() const {
  return in_escape_ || utf8_.HasPending();
}

}  // namespace terdoc
