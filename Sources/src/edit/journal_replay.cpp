#include "edit/journal_replay.h"

#include <cstdint>
#include <string>

namespace terdoc {
namespace {

bool IsValidCodePoint(std::uint32_t value) {
  return value != 0 && value <= 0x10FFFF &&
         (value < 0xD800 || value > 0xDFFF);
}

}  // namespace

ReplayResult ReplayJournal(const std::vector<JournalRecord>& records,
                           PieceTable& buffer) {
  ReplayResult result;
  for (const JournalRecord& record : records) {
    const std::size_t length = buffer.Length();
    if (record.position > length) break;
    const auto position = static_cast<std::size_t>(record.position);
    if (record.op == JournalOp::kInsert) {
      if (!IsValidCodePoint(record.value)) break;
      buffer.Insert(position, std::u32string(1, record.value));
      result.cursor = position + 1;
    } else {
      if (record.value == 0 || record.value > length - position) break;
      buffer.Erase(position, record.value);
      result.cursor = position;
    }
    ++result.applied;
  }
  return result;
}

}  // namespace terdoc
