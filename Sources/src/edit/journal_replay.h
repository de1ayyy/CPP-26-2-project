// 강제 종료 후 복구: 입력 기록을 문서에 다시 적용함.
// 입력 기록은 마지막으로 저장한 문서를 기준으로 하므로, 저장된 문서를 읽은
// 버퍼에 기록을 차례로 적용하면 꺼지기 직전의 내용이 됨.

#ifndef TERDOC_EDIT_JOURNAL_REPLAY_H_
#define TERDOC_EDIT_JOURNAL_REPLAY_H_

#include <cstddef>
#include <vector>

#include "edit/piece_table.h"
#include "file/input_journal.h"

namespace terdoc {

struct ReplayResult {
  std::size_t applied = 0;  // 적용한 기록 수 (앞에서부터)
  std::size_t cursor = 0;   // 마지막으로 바꾼 곳 (복구 뒤 커서 위치)
};

// records를 앞에서부터 buffer에 적용함. 문서 범위를 벗어나거나 글자 코드가
// 잘못된 기록을 만나면 거기서 멈춤(문서가 기록과 다르게 바뀐 경우).
ReplayResult ReplayJournal(const std::vector<JournalRecord>& records,
                           PieceTable& buffer);

}  // namespace terdoc

#endif  // TERDOC_EDIT_JOURNAL_REPLAY_H_
