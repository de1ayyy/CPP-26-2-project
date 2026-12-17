#include "text/utf8.h"

#include <cstddef>

namespace terdoc {
namespace {

struct Range {
  CodePoint first;
  CodePoint last;
};

// 화면에서 두 칸을 차지하는 글자 범위 (유니코드 East Asian Width가 W, F인 주요 범위)
constexpr Range kWideRanges[] = {
    {0x1100, 0x115F},    // 한글 자모 초성
    {0x2E80, 0x303E},    // 한중일 부수와 기호
    {0x3041, 0x33FF},    // 가나, 한글 호환 자모(ㄱ~ㅣ), 한중일 기호
    {0x3400, 0x4DBF},    // 한자 확장 A
    {0x4E00, 0x9FFF},    // 한자
    {0xA000, 0xA4CF},    // 이 문자
    {0xA960, 0xA97F},    // 한글 자모 확장 A (옛 초성)
    {0xAC00, 0xD7A3},    // 한글 음절 (가~힣)
    {0xF900, 0xFAFF},    // 한자 호환
    {0xFE30, 0xFE4F},    // 한중일 호환 형태
    {0xFF00, 0xFF60},    // 전각 문자
    {0xFFE0, 0xFFE6},    // 전각 기호
    {0x1F300, 0x1F64F},  // 그림 문자
    {0x1F900, 0x1F9FF},  // 그림 문자 보충
    {0x20000, 0x3FFFD},  // 한자 확장 B 이후
};

// 앞 글자에 붙어서 칸을 차지하지 않는 글자 범위
constexpr Range kZeroWidthRanges[] = {
    {0x0300, 0x036F},  // 결합 발음 구별 기호
    {0x1160, 0x11FF},  // 한글 자모 중성과 종성 (초성에 붙음)
    {0x200B, 0x200F},  // 폭 없는 공백, 글자 방향 표시
    {0xD7B0, 0xD7FF},  // 한글 자모 확장 B (중성과 종성)
    {0xFE00, 0xFE0F},  // 이체자 선택자
};

template <std::size_t N>
bool InRanges(CodePoint code_point, const Range (&ranges)[N]) {
  for (const Range& range : ranges) {
    if (code_point >= range.first && code_point <= range.last) return true;
  }
  return false;
}

}  // namespace

void Utf8Decoder::Feed(unsigned char byte, std::vector<CodePoint>& out) {
  if (remaining_ > 0) {
    if ((byte & 0xC0) == 0x80) {  // 이어지는 바이트 (10xxxxxx)
      value_ = (value_ << 6) | (byte & 0x3F);
      if (--remaining_ == 0) out.push_back(Finish());
      return;
    }
    // 이어지는 바이트가 와야 할 자리에 다른 바이트가 옴: 앞 글자는 깨진 것으로 보고
    // 지금 바이트는 새 글자의 시작으로 다시 처리함.
    remaining_ = 0;
    out.push_back(kReplacementChar);
  }

  if (byte < 0x80) {
    out.push_back(byte);
  } else if ((byte & 0xE0) == 0xC0) {
    Start(byte & 0x1F, 1);
  } else if ((byte & 0xF0) == 0xE0) {
    Start(byte & 0x0F, 2);
  } else if ((byte & 0xF8) == 0xF0) {
    Start(byte & 0x07, 3);
  } else {
    out.push_back(kReplacementChar);  // 홀로 온 이어지는 바이트, 또는 0xF8 이상
  }
}

void Utf8Decoder::Start(CodePoint bits, int continuation_bytes) {
  value_ = bits;
  remaining_ = continuation_bytes;
  length_ = continuation_bytes + 1;
}

CodePoint Utf8Decoder::Finish() const {
  // 같은 글자를 필요 이상으로 긴 바이트로 쓴 경우(overlong)도 잘못된 입력으로 봄.
  const CodePoint minimum =
      length_ == 2 ? 0x80 : length_ == 3 ? 0x800 : 0x10000;
  const bool surrogate = value_ >= 0xD800 && value_ <= 0xDFFF;
  if (value_ < minimum || value_ > 0x10FFFF || surrogate) {
    return kReplacementChar;
  }
  return value_;
}

namespace {

// 글자 수 어림: 이어지는 바이트(10xxxxxx)가 아닌 바이트 수.
// 올바른 UTF-8이면 글자 수와 같음 (한글은 3바이트가 1글자라 바이트 수의 1/3)
std::size_t CountLeadBytes(const std::string& text, std::size_t offset) {
  std::size_t count = 0;
  for (std::size_t i = offset; i < text.size(); ++i) {
    if ((static_cast<unsigned char>(text[i]) & 0xC0) != 0x80) ++count;
  }
  return count;
}

}  // namespace

std::u32string DecodeUtf8Text(const std::string& text, std::size_t offset) {
  std::u32string out;
  if (offset >= text.size()) return out;
  out.reserve(CountLeadBytes(text, offset));
  // 조금씩 모아 옮겨서 Utf8Decoder를 그대로 씀
  std::vector<CodePoint> chunk;
  chunk.reserve(4096);
  Utf8Decoder decoder;
  for (std::size_t i = offset; i < text.size(); ++i) {
    decoder.Feed(static_cast<unsigned char>(text[i]), chunk);
    if (chunk.size() >= 4000) {
      out.append(chunk.begin(), chunk.end());
      chunk.clear();
    }
  }
  if (decoder.HasPending()) chunk.push_back(kReplacementChar);
  out.append(chunk.begin(), chunk.end());
  return out;
}

std::vector<CodePoint> DecodeUtf8(const std::string& text) {
  std::vector<CodePoint> code_points;
  code_points.reserve(CountLeadBytes(text, 0));
  Utf8Decoder decoder;
  for (char c : text) decoder.Feed(static_cast<unsigned char>(c), code_points);
  if (decoder.HasPending()) code_points.push_back(kReplacementChar);
  return code_points;
}

void AppendUtf8(CodePoint code_point, std::string& out) {
  if (code_point > 0x10FFFF || (code_point >= 0xD800 && code_point <= 0xDFFF)) {
    code_point = kReplacementChar;
  }
  if (code_point < 0x80) {
    out += static_cast<char>(code_point);
  } else if (code_point < 0x800) {
    out += static_cast<char>(0xC0 | (code_point >> 6));
    out += static_cast<char>(0x80 | (code_point & 0x3F));
  } else if (code_point < 0x10000) {
    out += static_cast<char>(0xE0 | (code_point >> 12));
    out += static_cast<char>(0x80 | ((code_point >> 6) & 0x3F));
    out += static_cast<char>(0x80 | (code_point & 0x3F));
  } else {
    out += static_cast<char>(0xF0 | (code_point >> 18));
    out += static_cast<char>(0x80 | ((code_point >> 12) & 0x3F));
    out += static_cast<char>(0x80 | ((code_point >> 6) & 0x3F));
    out += static_cast<char>(0x80 | (code_point & 0x3F));
  }
}

std::string EncodeUtf8(const std::vector<CodePoint>& code_points) {
  std::string text;
  for (CodePoint code_point : code_points) AppendUtf8(code_point, text);
  return text;
}

int DisplayWidth(CodePoint code_point) {
  if (code_point < 0x20 || (code_point >= 0x7F && code_point < 0xA0)) {
    return 0;  // 제어 문자
  }
  if (InRanges(code_point, kZeroWidthRanges)) return 0;
  if (InRanges(code_point, kWideRanges)) return 2;
  return 1;
}

int DisplayWidth(const std::string& text) {
  int width = 0;
  for (CodePoint code_point : DecodeUtf8(text)) {
    width += DisplayWidth(code_point);
  }
  return width;
}

}  // namespace terdoc
