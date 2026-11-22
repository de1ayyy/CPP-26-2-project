// 두벌식 자판으로 입력한 자모를 한글 글자로 조합함.
// 운영체제 입력기 없이도 영문 자판의 키(r, k, s ...)로 한글을 쓸 수 있게 함.

#ifndef TERDOC_INPUT_HANGUL_COMPOSER_H_
#define TERDOC_INPUT_HANGUL_COMPOSER_H_

#include <vector>

#include "text/utf8.h"

namespace terdoc {

// 영문 자판의 키를 두벌식 배열의 자모(ㄱ~ㅣ)로 바꿈. 자모 키가 아니면 0을 반환함.
// Shift를 누른 Q, W, E, R, T, O, P는 쌍자음과 ㅒ, ㅖ가 됨.
CodePoint DubeolsikJamo(CodePoint key);

class HangulComposer {
 public:
  // 자모 하나를 넣음. 조합이 끝난 글자는 committed 뒤에 붙임.
  void Input(CodePoint jamo, std::vector<CodePoint>& committed);

  // 조합 중인 글자에서 마지막에 넣은 자모 하나를 지움.
  // 조합 중인 글자가 없으면 false를 반환함 (이때는 앞 글자를 지워야 함).
  bool Backspace();

  // 조합 중인 글자를 완성해 committed 뒤에 붙이고 조합을 끝냄.
  void Commit(std::vector<CodePoint>& committed);

  // 조합 중인 글자. 없으면 0.
  CodePoint Composing() const;
  bool IsComposing() const { return !history_.empty(); }

 private:
  // 조합 중인 글자의 자모. 비어 있으면 0.
  struct Syllable {
    CodePoint choseong = 0;   // 초성
    CodePoint jungseong = 0;  // 중성
    CodePoint jongseong = 0;  // 종성 (받침)
  };

  // 지금 상태를 기록해 두고 next로 바꿈. 기록은 자모 단위 지우기에 씀.
  void Push(const Syllable& next);
  // 지금 글자를 완성하고 next로 새 글자를 시작함.
  void Restart(const Syllable& next, std::vector<CodePoint>& committed);

  Syllable current_;
  std::vector<Syllable> history_;
};

}  // namespace terdoc

#endif  // TERDOC_INPUT_HANGUL_COMPOSER_H_
