// 강제 종료 후 복구를 위한 입력 기록(.tdoc.journal).
// 문서를 바꾼 일 하나(글자 하나 넣기, 글자 몇 개 지우기)를 24바이트 고정 크기
// 기록 하나로 파일 끝에 덧붙임. 크기가 고정이라 마지막 기록이 쓰다 끊겨도
// 그 앞까지는 그대로 읽을 수 있고, 기록마다 검사값을 두어 깨진 기록을 찾음.
//
// 파일 구조: 머리말 8바이트("TDJOUR1\n") 뒤에 기록이 이어짐.
// 기록 구조(정수는 모두 리틀 엔디언):
//   0      종류 (1 = 넣기, 2 = 지우기)
//   1~3    0으로 채움
//   4~7    넣기는 글자 코드, 지우기는 지운 글자 수
//   8~15   위치(문서 처음부터 센 글자 수)
//   16~19  일련번호(0부터 1씩 늘어남)
//   20~23  0~19바이트의 FNV-1a 32비트 검사값

#ifndef TERDOC_FILE_INPUT_JOURNAL_H_
#define TERDOC_FILE_INPUT_JOURNAL_H_

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace terdoc {

constexpr std::size_t kJournalRecordSize = 24;
constexpr char kJournalHeader[] = "TDJOUR1\n";
constexpr std::size_t kJournalHeaderSize = sizeof(kJournalHeader) - 1;

enum class JournalOp : std::uint8_t {
  kInsert = 1,  // position에 글자 value 하나를 넣음
  kErase = 2,   // position부터 value개 글자를 지움
};

struct JournalRecord {
  JournalOp op = JournalOp::kInsert;
  std::uint64_t position = 0;
  std::uint32_t value = 0;
  std::uint32_t sequence = 0;
};

bool operator==(const JournalRecord& a, const JournalRecord& b);

using JournalBytes = std::array<unsigned char, kJournalRecordSize>;

// 기록 하나를 24바이트로 바꿈
JournalBytes EncodeRecord(const JournalRecord& record);

// 24바이트를 기록으로 바꿈. 검사값이 맞지 않거나 종류가 잘못되면 false.
bool DecodeRecord(const JournalBytes& bytes, JournalRecord& record);

// 여러 글자를 넣은 일을 글자마다 기록 하나로 나눔.
// 일련번호는 first_sequence부터 붙임.
std::vector<JournalRecord> InsertRecords(std::uint64_t position,
                                         const std::u32string& text,
                                         std::uint32_t first_sequence);

// 기록을 path 끝에 덧붙임. 파일이 없거나 비어 있으면 머리말부터 씀.
// 실패하면 error에 이유를 적고 false를 반환함.
bool AppendJournal(const std::string& path,
                   const std::vector<JournalRecord>& records,
                   std::string& error);

enum class JournalReadResult {
  kOk,           // 모든 기록을 읽음
  kDamagedTail,  // 앞부분만 읽음 (뒤쪽이 끊기거나 깨짐)
  kNotFound,     // 기록 파일이 없음
  kNotJournal,   // 입력 기록 파일이 아님
  kReadError,    // 파일을 읽을 수 없음
};

// path의 기록을 처음부터 읽음. 깨진 기록이나 일련번호가 건너뛴 기록을 만나면
// 거기서 멈추고, 그 앞까지 읽은 기록을 records에 넣음.
JournalReadResult ReadJournal(const std::string& path,
                              std::vector<JournalRecord>& records);

// 편집하는 동안 입력 기록 파일을 열어 두고 기록을 덧붙이는 클래스.
// 덧붙일 때마다 운영체제 버퍼까지 비우고 디스크에 내려(fsync, Windows는
// _commit) 프로그램이나 컴퓨터가 갑자기 꺼져도 써 둔 기록이 남게 함.
class JournalWriter {
 public:
  JournalWriter() = default;
  ~JournalWriter();
  JournalWriter(const JournalWriter&) = delete;
  JournalWriter& operator=(const JournalWriter&) = delete;

  // path에 기록 파일을 새로 만들고(있으면 비움) 머리말을 씀.
  // 실패하면 error에 이유를 적고 false를 반환함.
  bool Start(const std::string& path, std::string& error);
  // 강제 종료 뒤 남은 기록 파일을 이어서 씀. 앞의 kept개 기록만 남기고
  // 뒤쪽(깨졌거나 복구하지 못한 기록)은 잘라 냄. 일련번호는 kept부터 셈.
  bool Resume(const std::string& path, std::size_t kept, std::string& error);
  // 기록을 덧붙이고 디스크에 내림. 일련번호는 이어지도록 여기서 붙임.
  bool Append(std::vector<JournalRecord> records, std::string& error);
  // 문서를 저장한 뒤 부름. 기록을 비우고 일련번호를 0부터 다시 셈.
  bool Restart(std::string& error);
  // 파일을 닫고 지움. 정상적으로 끝낼 때 부름.
  void Discard();

  bool is_open() const { return file_ != nullptr; }
  std::uint32_t next_sequence() const { return next_sequence_; }

 private:
  void Close();

  std::FILE* file_ = nullptr;
  std::string path_;
  std::uint32_t next_sequence_ = 0;
};

}  // namespace terdoc

#endif  // TERDOC_FILE_INPUT_JOURNAL_H_
