// 입력 기록의 고정 크기 형식, 쓰기와 읽기를 확인함.

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "file/input_journal.h"
#include "test_runner.h"

using terdoc::AppendJournal;
using terdoc::DecodeRecord;
using terdoc::EncodeRecord;
using terdoc::InsertRecords;
using terdoc::JournalBytes;
using terdoc::JournalOp;
using terdoc::JournalReadResult;
using terdoc::JournalRecord;
using terdoc::ReadJournal;

namespace {

class TempDir {
 public:
  TempDir()
      : path_(std::filesystem::temp_directory_path() /
              "terdoc_test_journal") {
    std::filesystem::remove_all(path_);
    std::filesystem::create_directories(path_);
  }
  ~TempDir() {
    std::error_code ignored;
    std::filesystem::remove_all(path_, ignored);
  }
  std::string File(const std::string& name) const {
    return (path_ / std::filesystem::u8path(name)).u8string();
  }

 private:
  std::filesystem::path path_;
};

JournalRecord Erase(std::uint64_t position, std::uint32_t count,
                    std::uint32_t sequence) {
  JournalRecord record;
  record.op = JournalOp::kErase;
  record.position = position;
  record.value = count;
  record.sequence = sequence;
  return record;
}

std::uintmax_t SizeOf(const std::string& path) {
  return std::filesystem::file_size(std::filesystem::u8path(path));
}

}  // namespace

TEST(InputJournal, EncodesFixedSizeLittleEndian) {
  JournalRecord record;
  record.op = JournalOp::kInsert;
  record.position = 0x0102030405060708ull;
  record.value = U'한';  // U+D55C
  record.sequence = 7;
  const JournalBytes bytes = EncodeRecord(record);
  EXPECT_EQ(bytes.size(), std::size_t{24});
  EXPECT_EQ(int{bytes[0]}, 1);
  EXPECT_EQ(int{bytes[4]}, 0x5C);
  EXPECT_EQ(int{bytes[5]}, 0xD5);
  EXPECT_EQ(int{bytes[8]}, 0x08);
  EXPECT_EQ(int{bytes[15]}, 0x01);
  EXPECT_EQ(int{bytes[16]}, 7);

  JournalRecord decoded;
  EXPECT_TRUE(DecodeRecord(bytes, decoded));
  EXPECT_TRUE(decoded == record);
}

TEST(InputJournal, RejectsDamagedRecord) {
  JournalBytes bytes = EncodeRecord(Erase(3, 2, 0));
  JournalRecord decoded;
  EXPECT_TRUE(DecodeRecord(bytes, decoded));
  bytes[9] ^= 0x01;  // 위치 한 비트가 바뀜
  EXPECT_FALSE(DecodeRecord(bytes, decoded));

  JournalBytes zeros{};  // 쓰다 만 0바이트 영역
  EXPECT_FALSE(DecodeRecord(zeros, decoded));
}

TEST(InputJournal, SplitsInsertIntoOneRecordPerCharacter) {
  const std::vector<JournalRecord> records = InsertRecords(5, U"장애", 3);
  EXPECT_EQ(records.size(), std::size_t{2});
  EXPECT_EQ(records[0].position, std::uint64_t{5});
  EXPECT_EQ(records[0].value, std::uint32_t{U'장'});
  EXPECT_EQ(records[0].sequence, std::uint32_t{3});
  EXPECT_EQ(records[1].position, std::uint64_t{6});
  EXPECT_EQ(records[1].value, std::uint32_t{U'애'});
  EXPECT_EQ(records[1].sequence, std::uint32_t{4});
}

TEST(InputJournal, AppendsAndReadsBack) {
  TempDir dir;
  const std::string path = dir.File("보고서.tdoc.journal");
  std::string error;
  std::vector<JournalRecord> written = InsertRecords(0, U"web", 0);
  EXPECT_TRUE(AppendJournal(path, written, error));
  EXPECT_TRUE(AppendJournal(path, {Erase(1, 2, 3)}, error));
  written.push_back(Erase(1, 2, 3));
  EXPECT_EQ(SizeOf(path), std::uintmax_t{8 + 24 * 4});  // 머리말은 한 번만

  std::vector<JournalRecord> read;
  EXPECT_TRUE(ReadJournal(path, read) == JournalReadResult::kOk);
  EXPECT_EQ(read.size(), written.size());
  EXPECT_TRUE(read == written);
}

TEST(InputJournal, KeepsRecordsBeforeTornWrite) {
  TempDir dir;
  const std::string path = dir.File("a.journal");
  std::string error;
  EXPECT_TRUE(AppendJournal(path, InsertRecords(0, U"가나다", 0), error));
  {
    // 네 번째 기록을 쓰다가 10바이트에서 끊긴 상황
    std::ofstream out(std::filesystem::u8path(path),
                      std::ios::binary | std::ios::app);
    const JournalBytes bytes = EncodeRecord(Erase(0, 1, 3));
    out.write(reinterpret_cast<const char*>(bytes.data()), 10);
  }
  std::vector<JournalRecord> read;
  EXPECT_TRUE(ReadJournal(path, read) == JournalReadResult::kDamagedTail);
  EXPECT_EQ(read.size(), std::size_t{3});
}

TEST(InputJournal, StopsAtSequenceGap) {
  TempDir dir;
  const std::string path = dir.File("b.journal");
  std::string error;
  EXPECT_TRUE(AppendJournal(path, InsertRecords(0, U"ab", 0), error));
  EXPECT_TRUE(AppendJournal(path, {Erase(0, 1, 5)}, error));  // 2가 아님
  std::vector<JournalRecord> read;
  EXPECT_TRUE(ReadJournal(path, read) == JournalReadResult::kDamagedTail);
  EXPECT_EQ(read.size(), std::size_t{2});
}

TEST(InputJournal, ReportsMissingAndOtherFiles) {
  TempDir dir;
  std::vector<JournalRecord> read;
  EXPECT_TRUE(ReadJournal(dir.File("없음.journal"), read) ==
              JournalReadResult::kNotFound);

  const std::string other = dir.File("memo.txt");
  {
    std::ofstream out(std::filesystem::u8path(other));
    out << "그냥 텍스트 파일\n";
  }
  EXPECT_TRUE(ReadJournal(other, read) == JournalReadResult::kNotJournal);

  // 머리말만 있는 빈 기록은 정상
  const std::string empty = dir.File("empty.journal");
  std::string error;
  EXPECT_TRUE(AppendJournal(empty, {}, error));
  EXPECT_TRUE(ReadJournal(empty, read) == JournalReadResult::kOk);
  EXPECT_TRUE(read.empty());
}

TEST(InputJournal, ReportsUnwritablePath) {
  TempDir dir;
  std::string error;
  EXPECT_FALSE(AppendJournal(dir.File("없는폴더/a.journal"),
                             InsertRecords(0, U"a", 0), error));
  EXPECT_FALSE(error.empty());
}

TEST(JournalWriter, NumbersRecordsAndSyncsEachAppend) {
  TempDir dir;
  const std::string path = dir.File("문서.tdoc.journal");
  terdoc::JournalWriter writer;
  std::string error;
  EXPECT_TRUE(writer.Start(path, error));
  EXPECT_EQ(SizeOf(path), std::uintmax_t{8});  // 머리말만 있음

  // 일련번호는 넘긴 값과 상관없이 0부터 이어서 붙임
  EXPECT_TRUE(writer.Append(InsertRecords(0, U"ab", 7), error));
  EXPECT_TRUE(writer.Append({Erase(0, 1, 0)}, error));
  EXPECT_EQ(writer.next_sequence(), std::uint32_t{3});
  // 닫지 않아도 파일에 이미 들어가 있음
  std::vector<JournalRecord> read;
  EXPECT_TRUE(ReadJournal(path, read) == JournalReadResult::kOk);
  EXPECT_EQ(read.size(), std::size_t{3});
  EXPECT_EQ(read[0].sequence, std::uint32_t{0});
  EXPECT_TRUE(read[2] == Erase(0, 1, 2));
}

TEST(JournalWriter, RestartsAndDiscards) {
  TempDir dir;
  const std::string path = dir.File("c.journal");
  terdoc::JournalWriter writer;
  std::string error;
  EXPECT_TRUE(writer.Start(path, error));
  EXPECT_TRUE(writer.Append(InsertRecords(0, U"가나", 0), error));
  EXPECT_TRUE(writer.Restart(error));  // 저장한 뒤처럼 비움
  EXPECT_EQ(SizeOf(path), std::uintmax_t{8});
  EXPECT_TRUE(writer.Append(InsertRecords(2, U"다", 0), error));
  std::vector<JournalRecord> read;
  EXPECT_TRUE(ReadJournal(path, read) == JournalReadResult::kOk);
  EXPECT_EQ(read.size(), std::size_t{1});
  EXPECT_EQ(read[0].sequence, std::uint32_t{0});

  writer.Discard();
  EXPECT_FALSE(writer.is_open());
  EXPECT_FALSE(std::filesystem::exists(std::filesystem::u8path(path)));
  EXPECT_FALSE(writer.Append(InsertRecords(0, U"a", 0), error));
}

TEST(JournalWriter, ReportsUnwritablePath) {
  TempDir dir;
  terdoc::JournalWriter writer;
  std::string error;
  EXPECT_FALSE(writer.Start(dir.File("없는폴더/a.journal"), error));
  EXPECT_FALSE(error.empty());
  EXPECT_FALSE(writer.is_open());
}

TEST(JournalWriter, ResumesAfterKeptRecords) {
  TempDir dir;
  const std::string path = dir.File("d.journal");
  std::string error;
  EXPECT_TRUE(AppendJournal(path, InsertRecords(0, U"가나다", 0), error));
  {
    std::ofstream torn(std::filesystem::u8path(path),
                       std::ios::binary | std::ios::app);
    torn << "torn";  // 쓰다 끊긴 기록
  }
  terdoc::JournalWriter writer;
  EXPECT_TRUE(writer.Resume(path, 2, error));  // 앞의 두 기록만 남김
  EXPECT_EQ(writer.next_sequence(), std::uint32_t{2});
  EXPECT_EQ(SizeOf(path), std::uintmax_t{8 + 2 * 24});
  EXPECT_TRUE(writer.Append(InsertRecords(2, U"라", 0), error));
  std::vector<JournalRecord> read;
  EXPECT_TRUE(ReadJournal(path, read) == JournalReadResult::kOk);
  EXPECT_EQ(read.size(), std::size_t{3});
  EXPECT_EQ(read[2].value, std::uint32_t{U'라'});
  EXPECT_EQ(read[2].sequence, std::uint32_t{2});
  writer.Discard();
  EXPECT_FALSE(writer.Resume(dir.File("없는폴더/e.journal"), 0, error));
}
