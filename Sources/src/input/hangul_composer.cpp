#include "input/hangul_composer.h"

#include <cstddef>

namespace terdoc {
namespace {

// 한글 음절 = 0xAC00 + (초성 번호 × 21 + 중성 번호) × 28 + 종성 번호
constexpr CodePoint kSyllableBase = 0xAC00;
constexpr int kJungseongCount = 21;
constexpr int kJongseongCount = 28;

constexpr CodePoint kChoseong[] = {
    U'ㄱ', U'ㄲ', U'ㄴ', U'ㄷ', U'ㄸ', U'ㄹ', U'ㅁ', U'ㅂ', U'ㅃ', U'ㅅ',
    U'ㅆ', U'ㅇ', U'ㅈ', U'ㅉ', U'ㅊ', U'ㅋ', U'ㅌ', U'ㅍ', U'ㅎ'};
constexpr CodePoint kJungseong[] = {
    U'ㅏ', U'ㅐ', U'ㅑ', U'ㅒ', U'ㅓ', U'ㅔ', U'ㅕ', U'ㅖ', U'ㅗ', U'ㅘ', U'ㅙ',
    U'ㅚ', U'ㅛ', U'ㅜ', U'ㅝ', U'ㅞ', U'ㅟ', U'ㅠ', U'ㅡ', U'ㅢ', U'ㅣ'};
// 0번은 받침 없음. ㄸ, ㅃ, ㅉ는 받침이 될 수 없음.
constexpr CodePoint kJongseong[] = {
    0,     U'ㄱ', U'ㄲ', U'ㄳ', U'ㄴ', U'ㄵ', U'ㄶ', U'ㄷ', U'ㄹ', U'ㄺ',
    U'ㄻ', U'ㄼ', U'ㄽ', U'ㄾ', U'ㄿ', U'ㅀ', U'ㅁ', U'ㅂ', U'ㅄ', U'ㅅ',
    U'ㅆ', U'ㅇ', U'ㅈ', U'ㅊ', U'ㅋ', U'ㅌ', U'ㅍ', U'ㅎ'};

// 두 자모를 합친 겹모음과 겹받침
struct Combination {
  CodePoint first;
  CodePoint second;
  CodePoint result;
};
constexpr Combination kDoubleVowels[] = {
    {U'ㅗ', U'ㅏ', U'ㅘ'}, {U'ㅗ', U'ㅐ', U'ㅙ'}, {U'ㅗ', U'ㅣ', U'ㅚ'},
    {U'ㅜ', U'ㅓ', U'ㅝ'}, {U'ㅜ', U'ㅔ', U'ㅞ'}, {U'ㅜ', U'ㅣ', U'ㅟ'},
    {U'ㅡ', U'ㅣ', U'ㅢ'}};
constexpr Combination kDoubleFinals[] = {
    {U'ㄱ', U'ㅅ', U'ㄳ'}, {U'ㄴ', U'ㅈ', U'ㄵ'}, {U'ㄴ', U'ㅎ', U'ㄶ'},
    {U'ㄹ', U'ㄱ', U'ㄺ'}, {U'ㄹ', U'ㅁ', U'ㄻ'}, {U'ㄹ', U'ㅂ', U'ㄼ'},
    {U'ㄹ', U'ㅅ', U'ㄽ'}, {U'ㄹ', U'ㅌ', U'ㄾ'}, {U'ㄹ', U'ㅍ', U'ㄿ'},
    {U'ㄹ', U'ㅎ', U'ㅀ'}, {U'ㅂ', U'ㅅ', U'ㅄ'}};

// 두벌식 배열: 'a'부터 'z'까지 순서대로
constexpr CodePoint kLowerKeys[] = {
    U'ㅁ', U'ㅠ', U'ㅊ', U'ㅇ', U'ㄷ', U'ㄹ', U'ㅎ', U'ㅗ', U'ㅑ',  // a ~ i
    U'ㅓ', U'ㅏ', U'ㅣ', U'ㅡ', U'ㅜ', U'ㅐ', U'ㅔ', U'ㅂ', U'ㄱ',  // j ~ r
    U'ㄴ', U'ㅅ', U'ㅕ', U'ㅍ', U'ㅈ', U'ㅌ', U'ㅛ', U'ㅋ'};       // s ~ z

template <std::size_t N>
int IndexOf(const CodePoint (&table)[N], CodePoint jamo) {
  for (std::size_t i = 0; i < N; ++i) {
    if (table[i] == jamo) return static_cast<int>(i);
  }
  return -1;
}

template <std::size_t N>
CodePoint Combine(const Combination (&table)[N], CodePoint first,
                  CodePoint second) {
  for (const Combination& item : table) {
    if (item.first == first && item.second == second) return item.result;
  }
  return 0;
}

// 겹받침을 두 자모로 나눔. 겹받침이 아니면 false.
bool SplitFinal(CodePoint jongseong, CodePoint& first, CodePoint& second) {
  for (const Combination& item : kDoubleFinals) {
    if (item.result == jongseong) {
      first = item.first;
      second = item.second;
      return true;
    }
  }
  return false;
}

bool IsVowel(CodePoint jamo) { return jamo >= U'ㅏ' && jamo <= U'ㅣ'; }
bool IsConsonant(CodePoint jamo) { return jamo >= U'ㄱ' && jamo <= U'ㅎ'; }

}  // namespace

CodePoint DubeolsikJamo(CodePoint key) {
  switch (key) {
    case U'Q': return U'ㅃ';
    case U'W': return U'ㅉ';
    case U'E': return U'ㄸ';
    case U'R': return U'ㄲ';
    case U'T': return U'ㅆ';
    case U'O': return U'ㅒ';
    case U'P': return U'ㅖ';
    default: break;
  }
  if (key >= U'A' && key <= U'Z') key = key - U'A' + U'a';
  if (key >= U'a' && key <= U'z') return kLowerKeys[key - U'a'];
  return 0;
}

void HangulComposer::Input(CodePoint jamo, std::vector<CodePoint>& committed) {
  Syllable next = current_;
  if (IsConsonant(jamo)) {
    if (next.jungseong == 0) {
      // 비어 있으면 초성이 되고, 초성만 있으면 앞 자음을 끝내고 새로 시작함
      if (next.choseong == 0) {
        Push({jamo, 0, 0});
      } else {
        Restart({jamo, 0, 0}, committed);
      }
    } else if (next.choseong == 0) {
      Restart({jamo, 0, 0}, committed);  // 모음만 있는 글자 뒤의 자음
    } else if (next.jongseong == 0) {
      if (IndexOf(kJongseong, jamo) > 0) {
        next.jongseong = jamo;  // 받침
        Push(next);
      } else {
        Restart({jamo, 0, 0}, committed);  // ㄸ, ㅃ, ㅉ는 받침이 될 수 없음
      }
    } else {
      const CodePoint combined = Combine(kDoubleFinals, next.jongseong, jamo);
      if (combined != 0) {
        next.jongseong = combined;  // 겹받침 (예: ㄹ + ㄱ = ㄺ)
        Push(next);
      } else {
        Restart({jamo, 0, 0}, committed);
      }
    }
    return;
  }
  if (!IsVowel(jamo)) return;

  if (next.jongseong != 0) {
    // 받침 이동: '간' 뒤에 ㅏ가 오면 ㄴ이 다음 글자의 초성이 되어 '가나'가 됨.
    // 겹받침은 뒤 자음만 옮김 ('닭' + ㅣ = '달기').
    CodePoint stay = 0;
    CodePoint move = next.jongseong;
    SplitFinal(next.jongseong, stay, move);
    current_.jongseong = stay;
    Restart({move, 0, 0}, committed);
    Push({move, jamo, 0});
  } else if (next.jungseong != 0) {
    const CodePoint combined = Combine(kDoubleVowels, next.jungseong, jamo);
    if (combined != 0) {
      next.jungseong = combined;  // 겹모음 (예: ㅗ + ㅏ = ㅘ)
      Push(next);
    } else {
      Restart({0, jamo, 0}, committed);
    }
  } else {
    next.jungseong = jamo;
    Push(next);
  }
}

bool HangulComposer::Backspace() {
  if (history_.empty()) return false;
  current_ = history_.back();
  history_.pop_back();
  return true;
}

void HangulComposer::Commit(std::vector<CodePoint>& committed) {
  const CodePoint done = Composing();
  if (done != 0) committed.push_back(done);
  current_ = Syllable();
  history_.clear();
}

CodePoint HangulComposer::Composing() const {
  if (current_.choseong != 0 && current_.jungseong != 0) {
    const int choseong = IndexOf(kChoseong, current_.choseong);
    const int jungseong = IndexOf(kJungseong, current_.jungseong);
    const int jongseong = IndexOf(kJongseong, current_.jongseong);
    return kSyllableBase +
           static_cast<CodePoint>((choseong * kJungseongCount + jungseong) *
                                      kJongseongCount +
                                  jongseong);
  }
  if (current_.choseong != 0) return current_.choseong;
  return current_.jungseong;
}

void HangulComposer::Push(const Syllable& next) {
  history_.push_back(current_);
  current_ = next;
}

void HangulComposer::Restart(const Syllable& next,
                             std::vector<CodePoint>& committed) {
  Commit(committed);
  Push(next);
}

}  // namespace terdoc
