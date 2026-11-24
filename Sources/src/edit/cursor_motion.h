// 커서 이동 계산.
// 문서 글(UTF-32)과 커서 위치(글자 번호)를 받아 옮겨 갈 위치를 돌려줌.
// 한글처럼 화면에서 2칸인 글자가 섞여도 위아래로 움직일 때 같은 화면 칸에 머물도록
// 칸은 글자 수가 아니라 화면 폭으로 셈.

#ifndef TERDOC_EDIT_CURSOR_MOTION_H_
#define TERDOC_EDIT_CURSOR_MOTION_H_

#include <cstddef>
#include <string>

namespace terdoc {

// position이 들어 있는 줄의 첫 글자 위치
std::size_t LineStart(const std::u32string& text, std::size_t position);
// position이 들어 있는 줄의 끝 위치 (줄바꿈 글자 또는 문서 끝)
std::size_t LineEnd(const std::u32string& text, std::size_t position);

// 줄 처음부터 position까지의 화면 폭 (0부터 셈)
int ColumnOf(const std::u32string& text, std::size_t position);
// line_start에서 시작하는 줄에서 화면 칸 column에 가장 가까운 위치.
// 2칸 글자의 가운데에 걸리면 그 글자 앞에 둠. 줄이 짧으면 줄 끝을 돌려줌.
std::size_t PositionAtColumn(const std::u32string& text, std::size_t line_start,
                             int column);

// lines만큼 아래(음수면 위) 줄로 옮긴 위치. column은 머무를 화면 칸.
// 문서 처음이나 끝 줄을 넘어가면 그 줄에서 멈춤.
std::size_t MoveLines(const std::u32string& text, std::size_t position,
                      int lines, int column);

// 다음 단어의 처음. 단어는 공백과 줄바꿈으로 나눔.
std::size_t NextWord(const std::u32string& text, std::size_t position);
// 지금 단어(또는 앞 단어)의 처음
std::size_t PreviousWord(const std::u32string& text, std::size_t position);

}  // namespace terdoc

#endif  // TERDOC_EDIT_CURSOR_MOTION_H_
