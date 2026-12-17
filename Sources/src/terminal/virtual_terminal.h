// 출력 바이트를 받아 화면 칸 배열을 만드는 작은 가상 터미널.
// 부분 갱신 출력이 화면 전체를 다시 그린 것과 같은 화면을 만드는지 검사할
// 때 씀.
// 편집기와 Screen이 쓰는 제어 문자열만 해석함: 커서 이동(CUP), 줄·화면
// 지우기(EL, ED), 칸 끼워 넣기·지우기(ICH, DCH), 글자 속성(SGR),
// 스크롤 영역(DECSTBM), 밀기(SU, SD), 커서 숨기기와 보이기.
// 줄 끝 칸에 쓴 뒤에는 커서가 그 칸에 머물고(마지막 칸 표시), 다음 글자에서
// 줄을 넘김. 이때 EL은 커서가 있는 마지막 칸부터 지움.

#ifndef TERDOC_TERMINAL_VIRTUAL_TERMINAL_H_
#define TERDOC_TERMINAL_VIRTUAL_TERMINAL_H_

#include <string>
#include <vector>

namespace terdoc {

class VirtualTerminal {
 public:
  VirtualTerminal(int rows, int cols);

  // 터미널로 보낸 바이트를 해석해 화면에 반영함
  void Feed(const std::string& bytes);

  // 화면 줄들을 그대로 그린 화면을 만듦 (비교 기준)
  static VirtualTerminal Painted(int rows, int cols,
                                 const std::vector<std::string>& lines);

  // 두 화면의 글자와 속성이 모두 같으면 true
  bool SameScreen(const VirtualTerminal& other) const;
  // row번째 줄(1부터)의 글자. 속성이 있는 칸은 [속성 번호|글자]로 보여 줌
  std::string Row(int row) const;

  int cursor_row() const { return row_ + 1; }
  int cursor_col() const { return col_ + 1; }
  // 해석하지 못한 제어 문자열 수
  int unknown() const { return unknown_; }

 private:
  struct Cell {
    std::string text = " ";
    int attr = 0;
    bool tail = false;  // 폭 2칸 글자의 뒤 칸
  };

  void Put(const std::string& text, int width);
  void Control(const std::string& params, char final);
  void Erase(int row, int from, int to);
  void InsertCells(int count);  // ICH: 커서 칸에 빈칸을 끼워 넣고 뒤를 밂
  void DeleteCells(int count);  // DCH: 커서 칸부터 지우고 뒤를 당김
  void ScrollUp(int count);
  void ScrollDown(int count);
  void LineFeed();
  int Param(const std::string& params, int index, int fallback) const;

  int rows_;
  int cols_;
  std::vector<std::vector<Cell>> cells_;
  int row_ = 0;  // 0부터 세는 커서 위치
  int col_ = 0;
  bool wrap_pending_ = false;  // 줄 끝 칸에 쓴 뒤 다음 글자에서 줄을 넘김
  int attr_ = 0;
  int top_ = 0;  // 스크롤 영역
  int bottom_;
  int unknown_ = 0;
};

}  // namespace terdoc

#endif  // TERDOC_TERMINAL_VIRTUAL_TERMINAL_H_
