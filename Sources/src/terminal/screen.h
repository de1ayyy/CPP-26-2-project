// 화면 부분 갱신.
// 지난번에 그린 화면을 줄 단위로 기억해 두고, 새 화면과 비교해 바뀐 부분만
// 출력함.
// 1차: 바뀐 줄만 다시 출력함.
// 2차: 줄 안에서는 앞뒤로 같은 칸을 건너뛰고 달라진 칸만 보냄(가운데가
//      넓어지거나 좁아지면 칸 끼워 넣기 ICH, 칸 지우기 DCH). 줄들이 위아래로
//      밀렸으면 터미널의 스크롤 영역(DECSTBM)과 밀기(SU, SD)로 옮긴 뒤 남은
//      줄만 그림. 방법마다 출력을 만들어 보고 가장 짧은 것을 보냄.

#ifndef TERDOC_TERMINAL_SCREEN_H_
#define TERDOC_TERMINAL_SCREEN_H_

#include <string>
#include <vector>

namespace terdoc {

// 화면 줄들을 터미널에서 밀어 옮기는 방법
struct ScrollPlan {
  int top = 0;      // 0부터 세는 스크롤 영역의 첫 줄과 끝 줄
  int bottom = 0;
  int count = 0;    // 민 줄 수. + 위로, - 아래로, 0은 밀지 않음
  int matched = 0;  // 밀고 나면 다시 그리지 않아도 되는 줄 수
};

// 앞 화면 before를 밀어서 새 화면 after의 줄과 가장 많이 맞게 되는 방법을
// 위로 밀기와 아래로 밀기에서 하나씩 찾음. 맞는 줄이 없는 방향은 빠짐.
std::vector<ScrollPlan> GuessScrolls(const std::vector<std::string>& before,
                                     const std::vector<std::string>& after);

class Screen {
 public:
  // 2차에서 더한 두 방법을 따로 켜고 끔. 둘 다 끄면 1차와 같음.
  struct Options {
    bool char_diff = true;  // 줄 안에서 처음 달라진 칸부터만 보냄
    bool scroll = true;     // 밀린 줄을 터미널에서 옮김
  };

  Screen() = default;
  explicit Screen(Options options) : options_(options) {}

  // lines는 화면 줄마다 출력할 문자열(색, 반전 같은 속성 포함 가능)이고,
  // cursor_row, cursor_col은 1부터 세는 커서 위치임.
  // 바뀐 부분만 다시 그리는 출력 문자열을 반환함.
  std::string Render(const std::vector<std::string>& lines, int cursor_row,
                     int cursor_col);

  // 다음 Render에서 화면 전체를 다시 그림 (창 크기가 바뀌었을 때)
  void Invalidate() { shown_.clear(); }

  // 마지막 Render에서 다시 그린 줄 수
  int last_redrawn_rows() const { return last_redrawn_rows_; }
  // 마지막 Render에서 터미널에 민 줄 수 (위로 밀면 +, 아래로 밀면 -)
  int last_scrolled_rows() const { return last_scrolled_rows_; }

 private:
  // plan대로 밀고 남은 줄을 그리는 출력을 만듦. shown은 그리기 전 화면이고,
  // all이면 같은 줄도 다시 그림(1차의 전체 다시 그리기).
  std::string Draw(const std::vector<std::string>& lines,
                   const ScrollPlan& plan, std::vector<std::string> shown,
                   bool all, int& redrawn) const;
  // 한 줄을 before에서 after로 바꾸는 출력 (row는 1부터).
  // 바꿀 것이 없으면 빈 글
  std::string DrawRow(int row, const std::string& before,
                      const std::string& after) const;

  Options options_;
  std::vector<std::string> shown_;
  int last_redrawn_rows_ = 0;
  int last_scrolled_rows_ = 0;
};

}  // namespace terdoc

#endif  // TERDOC_TERMINAL_SCREEN_H_
