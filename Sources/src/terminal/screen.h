// 화면 부분 갱신 (1차).
// 지난번에 그린 화면을 줄 단위로 기억해 두고, 새 화면과 비교해 바뀐 줄만 다시 출력함.
// 글자 하나를 입력할 때 화면 전체가 아니라 그 줄만 보내므로 전송량이 줄어듦.

#ifndef TERDOC_TERMINAL_SCREEN_H_
#define TERDOC_TERMINAL_SCREEN_H_

#include <string>
#include <vector>

namespace terdoc {

class Screen {
 public:
  // lines는 화면 줄마다 출력할 문자열(색, 반전 같은 속성 포함 가능)이고,
  // cursor_row, cursor_col은 1부터 세는 커서 위치임.
  // 바뀐 줄만 다시 그리는 출력 문자열을 반환함.
  std::string Render(const std::vector<std::string>& lines, int cursor_row,
                     int cursor_col);

  // 다음 Render에서 화면 전체를 다시 그림 (창 크기가 바뀌었을 때)
  void Invalidate() { shown_.clear(); }

  // 마지막 Render에서 다시 그린 줄 수
  int last_redrawn_rows() const { return last_redrawn_rows_; }

 private:
  std::vector<std::string> shown_;
  int last_redrawn_rows_ = 0;
};

}  // namespace terdoc

#endif  // TERDOC_TERMINAL_SCREEN_H_
