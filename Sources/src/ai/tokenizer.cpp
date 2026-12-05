#include "ai/tokenizer.h"

#include "text/utf8.h"

namespace terdoc {
namespace {

constexpr CodePoint kFirstSyllable = 0xAC00;  // 가
constexpr CodePoint kLastSyllable = 0xD7A3;   // 힣
constexpr int kSyllablesPerChoseong = 21 * 28;  // 중성 21개 × 종성 28개

// 초성 19개를 호환 자모(ㄱ, ㄲ, ㄴ, ...)로 적은 표
constexpr CodePoint kChoseongJamo[] = {
    0x3131, 0x3132, 0x3134, 0x3137, 0x3138, 0x3139, 0x3141,
    0x3142, 0x3143, 0x3145, 0x3146, 0x3147, 0x3148, 0x3149,
    0x314A, 0x314B, 0x314C, 0x314D, 0x314E};

bool IsSyllable(CodePoint ch) {
  return ch >= kFirstSyllable && ch <= kLastSyllable;
}

bool IsAsciiWordChar(CodePoint ch) {
  return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
         (ch >= '0' && ch <= '9') || ch == '_';
}

// 호환 자모 중 자음(ㄱ~ㅎ)
bool IsConsonantJamo(CodePoint ch) { return ch >= 0x3131 && ch <= 0x314E; }

std::string ToUtf8(const std::vector<CodePoint>& chars, std::size_t begin,
                   std::size_t count) {
  std::string out;
  for (std::size_t i = begin; i < begin + count; ++i) AppendUtf8(chars[i], out);
  return out;
}

// 한글 음절이 이어진 구간 [begin, end)를 2-gram으로 나눔
void AddHangulTokens(const std::vector<CodePoint>& chars, std::size_t begin,
                     std::size_t end, bool with_unigrams,
                     std::vector<std::string>& tokens) {
  const std::size_t length = end - begin;
  if (length == 1) {
    tokens.push_back(ToUtf8(chars, begin, 1));
    return;
  }
  for (std::size_t i = begin; i + 1 < end; ++i) {
    tokens.push_back(ToUtf8(chars, i, 2));
  }
  if (with_unigrams) {
    for (std::size_t i = begin; i < end; ++i) {
      tokens.push_back(ToUtf8(chars, i, 1));
    }
  }
}

}  // namespace

std::vector<std::string> Tokenize(const std::string& text,
                                  bool with_unigrams) {
  const std::vector<CodePoint> chars = DecodeUtf8(text);
  std::vector<std::string> tokens;
  std::size_t i = 0;
  while (i < chars.size()) {
    std::size_t end = i;
    if (IsSyllable(chars[i])) {
      while (end < chars.size() && IsSyllable(chars[end])) ++end;
      AddHangulTokens(chars, i, end, with_unigrams, tokens);
    } else if (IsAsciiWordChar(chars[i])) {
      std::string word;
      while (end < chars.size() && IsAsciiWordChar(chars[end])) {
        CodePoint ch = chars[end++];
        if (ch >= 'A' && ch <= 'Z') ch = ch - 'A' + 'a';  // 대소문자 구분 없음
        word += static_cast<char>(ch);
      }
      tokens.push_back(word);
    } else {
      end = i + 1;  // 공백, 문장 부호, 그 밖의 글자는 경계로만 씀
    }
    i = end;
  }
  return tokens;
}

std::vector<std::string> TokenizeWords(const std::string& text) {
  std::vector<std::string> tokens;
  std::string word;
  for (CodePoint ch : DecodeUtf8(text)) {
    if (IsSyllable(ch) || IsAsciiWordChar(ch)) {
      if (ch >= 'A' && ch <= 'Z') ch = ch - 'A' + 'a';
      AppendUtf8(ch, word);
    } else if (!word.empty()) {  // 공백과 문장 부호에서 낱말을 끊음
      tokens.push_back(word);
      word.clear();
    }
  }
  if (!word.empty()) tokens.push_back(word);
  return tokens;
}

std::string Choseong(const std::string& text) {
  std::string out;
  for (CodePoint ch : DecodeUtf8(text)) {
    if (IsSyllable(ch)) {
      const int index = static_cast<int>(ch - kFirstSyllable) /
                        kSyllablesPerChoseong;
      AppendUtf8(kChoseongJamo[index], out);
    } else {
      AppendUtf8(ch, out);
    }
  }
  return out;
}

bool IsChoseongQuery(const std::string& text) {
  int consonants = 0;
  for (CodePoint ch : DecodeUtf8(text)) {
    if (IsConsonantJamo(ch)) {
      ++consonants;
    } else if (ch != ' ') {
      return false;
    }
  }
  return consonants >= 2;
}

}  // namespace terdoc
