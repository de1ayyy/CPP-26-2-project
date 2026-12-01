// 입력 기록을 문서에 다시 적용하는 복구를 확인함.

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "edit/journal_replay.h"
#include "edit/piece_table.h"
#include "file/input_journal.h"
#include "test_runner.h"

using terdoc::InsertRecords;
using terdoc::JournalOp;
using terdoc::JournalRecord;
using terdoc::PieceTable;
using terdoc::ReplayJournal;

namespace {

JournalRecord EraseRecord(std::uint64_t position, std::uint32_t count) {
  JournalRecord record;
  record.op = JournalOp::kErase;
  record.position = position;
  record.value = count;
  return record;
}

}  // namespace

TEST(JournalReplay, AppliesInsertsAndErasesInOrder) {
  PieceTable buffer(U"보고서");
  std::vector<JournalRecord> records = InsertRecords(0, U"장애 ", 0);
  records.push_back(EraseRecord(3, 3));       // "보고서" 지움
  const std::vector<JournalRecord> more = InsertRecords(3, U"원인", 0);
  records.insert(records.end(), more.begin(), more.end());
  const terdoc::ReplayResult result = ReplayJournal(records, buffer);
  EXPECT_EQ(result.applied, records.size());
  EXPECT_TRUE(buffer.Text() == U"장애 원인");
  EXPECT_EQ(result.cursor, std::size_t{5});
}

TEST(JournalReplay, StopsAtRecordOutsideDocument) {
  PieceTable buffer(U"abc");
  std::vector<JournalRecord> records = InsertRecords(3, U"d", 0);
  records.push_back(EraseRecord(2, 5));  // 문서보다 많이 지우려 함
  records.push_back(InsertRecords(0, U"x", 0)[0]);  // 멈춘 뒤라 적용 안 함
  terdoc::ReplayResult result = ReplayJournal(records, buffer);
  EXPECT_EQ(result.applied, std::size_t{1});
  EXPECT_TRUE(buffer.Text() == U"abcd");

  JournalRecord bad = InsertRecords(0, U"a", 0)[0];
  bad.value = 0xD800;  // 글자가 될 수 없는 코드
  result = ReplayJournal({bad}, buffer);
  EXPECT_EQ(result.applied, std::size_t{0});
  result = ReplayJournal(InsertRecords(9, U"a", 0), buffer);  // 끝보다 뒤
  EXPECT_EQ(result.applied, std::size_t{0});
  EXPECT_TRUE(buffer.Text() == U"abcd");
}
