#include "file/input_journal.h"

#include <filesystem>
#include <fstream>
#include <iterator>
#include <system_error>

namespace terdoc {
namespace {

constexpr std::size_t kChecksumOffset = 20;

std::filesystem::path PathOf(const std::string& path) {
  return std::filesystem::u8path(path);
}

// FNV-1a 32비트 해시. 짧은 기록의 깨짐을 찾는 데 쓰는 간단한 검사값.
std::uint32_t Fnv1a(const unsigned char* data, std::size_t size) {
  std::uint32_t hash = 2166136261u;
  for (std::size_t i = 0; i < size; ++i) {
    hash ^= data[i];
    hash *= 16777619u;
  }
  return hash;
}

void PutUint32(std::uint32_t value, unsigned char* out) {
  for (int i = 0; i < 4; ++i) {
    out[i] = static_cast<unsigned char>(value >> (8 * i));
  }
}

void PutUint64(std::uint64_t value, unsigned char* out) {
  for (int i = 0; i < 8; ++i) {
    out[i] = static_cast<unsigned char>(value >> (8 * i));
  }
}

std::uint32_t GetUint32(const unsigned char* in) {
  std::uint32_t value = 0;
  for (int i = 3; i >= 0; --i) value = (value << 8) | in[i];
  return value;
}

std::uint64_t GetUint64(const unsigned char* in) {
  std::uint64_t value = 0;
  for (int i = 7; i >= 0; --i) value = (value << 8) | in[i];
  return value;
}

}  // namespace

bool operator==(const JournalRecord& a, const JournalRecord& b) {
  return a.op == b.op && a.position == b.position && a.value == b.value &&
         a.sequence == b.sequence;
}

JournalBytes EncodeRecord(const JournalRecord& record) {
  JournalBytes bytes{};
  bytes[0] = static_cast<unsigned char>(record.op);
  PutUint32(record.value, &bytes[4]);
  PutUint64(record.position, &bytes[8]);
  PutUint32(record.sequence, &bytes[16]);
  PutUint32(Fnv1a(bytes.data(), kChecksumOffset), &bytes[kChecksumOffset]);
  return bytes;
}

bool DecodeRecord(const JournalBytes& bytes, JournalRecord& record) {
  if (GetUint32(&bytes[kChecksumOffset]) !=
      Fnv1a(bytes.data(), kChecksumOffset)) {
    return false;
  }
  if (bytes[1] != 0 || bytes[2] != 0 || bytes[3] != 0) return false;
  const unsigned char op = bytes[0];
  if (op != static_cast<unsigned char>(JournalOp::kInsert) &&
      op != static_cast<unsigned char>(JournalOp::kErase)) {
    return false;
  }
  record.op = static_cast<JournalOp>(op);
  record.value = GetUint32(&bytes[4]);
  record.position = GetUint64(&bytes[8]);
  record.sequence = GetUint32(&bytes[16]);
  return true;
}

std::vector<JournalRecord> InsertRecords(std::uint64_t position,
                                         const std::u32string& text,
                                         std::uint32_t first_sequence) {
  std::vector<JournalRecord> records;
  records.reserve(text.size());
  for (char32_t ch : text) {
    JournalRecord record;
    record.op = JournalOp::kInsert;
    record.position = position++;
    record.value = static_cast<std::uint32_t>(ch);
    record.sequence = first_sequence++;
    records.push_back(record);
  }
  return records;
}

bool AppendJournal(const std::string& path,
                   const std::vector<JournalRecord>& records,
                   std::string& error) {
  const std::filesystem::path file = PathOf(path);
  std::error_code code;
  const bool empty = !std::filesystem::exists(file, code) ||
                     std::filesystem::file_size(file, code) == 0;

  std::string bytes;
  if (empty) bytes.append(kJournalHeader, kJournalHeaderSize);
  for (const JournalRecord& record : records) {
    const JournalBytes encoded = EncodeRecord(record);
    bytes.append(reinterpret_cast<const char*>(encoded.data()),
                 encoded.size());
  }

  std::ofstream out(file, std::ios::binary | std::ios::app);
  if (!out) {
    error = "입력 기록 파일을 열 수 없음: " + path;
    return false;
  }
  out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
  out.close();
  if (!out) {
    error = "입력 기록을 쓰는 중 오류가 남: " + path;
    return false;
  }
  return true;
}

JournalReadResult ReadJournal(const std::string& path,
                              std::vector<JournalRecord>& records) {
  records.clear();
  const std::filesystem::path file = PathOf(path);
  std::error_code ignored;
  if (!std::filesystem::exists(file, ignored)) {
    return JournalReadResult::kNotFound;
  }

  std::ifstream in(file, std::ios::binary);
  if (!in) return JournalReadResult::kReadError;
  const std::string bytes((std::istreambuf_iterator<char>(in)),
                          std::istreambuf_iterator<char>());
  if (in.bad()) return JournalReadResult::kReadError;

  if (bytes.compare(0, kJournalHeaderSize, kJournalHeader) != 0) {
    return JournalReadResult::kNotJournal;
  }

  std::size_t offset = kJournalHeaderSize;
  while (offset + kJournalRecordSize <= bytes.size()) {
    JournalBytes chunk;
    for (std::size_t i = 0; i < kJournalRecordSize; ++i) {
      chunk[i] = static_cast<unsigned char>(bytes[offset + i]);
    }
    JournalRecord record;
    if (!DecodeRecord(chunk, record) ||
        record.sequence != static_cast<std::uint32_t>(records.size())) {
      return JournalReadResult::kDamagedTail;
    }
    records.push_back(record);
    offset += kJournalRecordSize;
  }
  return offset == bytes.size() ? JournalReadResult::kOk
                                : JournalReadResult::kDamagedTail;
}

}  // namespace terdoc
