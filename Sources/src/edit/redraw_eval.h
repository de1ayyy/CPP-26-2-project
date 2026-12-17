// 화면 부분 갱신의 전송량 측정.
// 편집기에 정해 둔 키를 차례로 누르며, 화면 전체를 다시 그리는 방법,
// 1차(바뀐 줄), 2차의 두 방법(글자 단위, 화면 밀기)과 2차 전체가 키 하나에
// 보내는 바이트를 비교함. 모든 출력을 가상 터미널에 넣어, 화면 전체를 그린
// 것과 같은 화면이 되는지도 셈.

#ifndef TERDOC_EDIT_REDRAW_EVAL_H_
#define TERDOC_EDIT_REDRAW_EVAL_H_

#include <iosfwd>
#include <string>
#include <vector>

#include "edit/editor.h"
#include "terminal/key.h"

namespace terdoc {

// 측정 상황 하나: 문서 본문, 시작할 때 누르는 키(측정에서 뺌), 측정하는 키
struct RedrawCase {
  std::string name;
  std::u32string text;
  std::vector<Key> setup;
  std::vector<Key> keys;
};

// 방법 하나의 결과
struct RedrawResult {
  long long bytes = 0;  // 측정하는 키에서 보낸 바이트 합
  int mismatches = 0;   // 가상 터미널 화면이 기준과 달랐던 키 수
};

// 방법 5개(전체, 1차, 글자 단위, 화면 밀기, 2차)의 결과를 이 순서로 냄.
// 문서는 folder 안에 임시로 저장해 열고, 끝나면 지움.
std::vector<RedrawResult> MeasureRedraw(const RedrawCase& test,
                                        ScreenSize size,
                                        const std::string& folder);

// terdoc --redraw-eval <보고서 폴더>
// 예시 보고서로 만든 문서에서 상황 7가지를 측정해 표로 보여 줌.
int RunRedrawEvalCommand(const std::vector<std::string>& args,
                         std::ostream& out, std::ostream& err);

}  // namespace terdoc

#endif  // TERDOC_EDIT_REDRAW_EVAL_H_
