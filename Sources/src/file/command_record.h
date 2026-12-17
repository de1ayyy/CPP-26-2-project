// 명령 결과와 로그 기록.
// 편집기에서 Ctrl+W로 입력한 명령을 셸로 실행하거나(@경로 시작-끝이면 로그
// 파일의 그 구간을 읽어) 실행 시각, 명령과 함께 문서에 넣을 글로 만듦.
// 로그 파일은 한 줄씩 읽어 필요한 구간만 넣으므로 큰 파일도 다 읽어 두지 않음.
// 기록 머리에 머리와 본문의 SHA-256 앞 16자리를 적어, 나중에 문서 안에서
// 기록을 고쳤는지 CheckRecords(--verify)로 확인함.
//
// 문서에 들어가는 모양:
//   [명령 기록] 2026-12-15 22:50 | df -h | 종료 0 | 2줄 | 해시 1a2b...
//   | Filesystem  Size  Used
//   | /dev/disk1  100G   97G
//   [기록 끝]

#ifndef TERDOC_FILE_COMMAND_RECORD_H_
#define TERDOC_FILE_COMMAND_RECORD_H_

#include <cstddef>
#include <string>
#include <vector>

namespace terdoc {

// 한 기록에 넣는 최대 줄 수. 넘으면 앞부분만 넣고 머리에 "200/350줄"로 적음
constexpr std::size_t kMaxRecordLines = 200;

struct RecordRequest {
  bool log = false;       // true면 로그 파일 구간, false면 셸 명령
  bool summary = false;   // true면 로그 구간 요약 (#경로, log도 true)
  std::string command;    // 셸 명령 (log가 false일 때)
  std::string path;       // 로그 파일 경로 (log가 true일 때)
  std::size_t first = 0;  // 로그 구간 첫 줄 (1부터)
  std::size_t last = 0;   // 로그 구간 끝 줄 (포함). 요약에서 0이면 파일 끝까지
};

// Ctrl+W 입력을 해석함. "@경로 시작-끝" 또는 "@경로 줄"은 로그 구간,
// "#경로 [시작-끝]"은 로그 요약(범위가 없으면 파일 전체), 나머지는 셸 명령.
// #은 셸에서 주석이라 명령으로 실행할 일이 없으므로 요약 표시로 씀.
// 잘못된 입력이면 error에 이유를 적고 false
bool ParseRecordRequest(const std::string& input, RecordRequest& request,
                        std::string& error);

struct RecordOutput {
  std::vector<std::string> lines;  // 넣을 줄 (최대 kMaxRecordLines개)
  std::size_t total_lines = 0;     // 원래 줄 수 (잘렸으면 lines보다 큼)
  int exit_code = 0;               // 셸 명령의 종료 코드
};

// 명령을 셸로 실행하고 표준 출력과 오류 출력을 함께 받음. 입력은 비워 둠.
// 출력 줄 끝의 빈칸은 지움.
// 실행하지 못하면 error에 이유를 적고 false
bool RunShellCommand(const std::string& command, RecordOutput& output,
                     std::string& error);
// 로그 파일의 first~last줄을 읽음. 파일이 그보다 짧으면 있는 줄까지만 읽음
bool ReadLogLines(const std::string& path, std::size_t first,
                  std::size_t last, RecordOutput& output, std::string& error);

// 출력 글을 줄로 나누고 넣을 수 있는 글자로 다듬음 (\r과 제어 문자는 빼고,
// 탭은 빈칸 4개, 잘못된 UTF-8은 U+FFFD). 줄 수가 넘치면 잘라 둠
void SplitOutput(const std::string& text, RecordOutput& output);

// 문서에 넣을 기록 글 (마지막 줄바꿈 포함)
std::string FormatRecord(const RecordRequest& request, const std::string& time,
                         const RecordOutput& output);

// 머리 줄 뒤에 해시를 붙이고, 줄마다 "| "를 붙인 본문과 끝 줄을 이어 기록 글을
// 만듦 (마지막 줄바꿈 포함). 명령 기록, 로그 기록, 로그 요약이 함께 씀
std::string SealRecord(const std::string& head,
                       const std::vector<std::string>& lines);

// 한 줄을 넣을 수 있는 글자로 다듬음 (제어 문자는 빼고 탭은 빈칸 4개)
std::string CleanRecordLine(const std::string& line);

// 명령·로그 기록, 로그 요약의 머리 줄인지
bool IsRecordHead(const std::string& line);
// 기록 끝 줄("[기록 끝]")인지
bool IsRecordEnd(const std::string& line);

// 입력 해석, 실행(또는 읽기), 글 만들기를 한 번에 함 (요약은 log_summary.h)
bool MakeRecord(const std::string& input, const std::string& time,
                std::string& record, std::string& error);

struct RecordCheck {
  std::size_t line = 0;  // 기록 머리가 있는 줄 (1부터)
  std::string header;    // 머리 줄 전체
  bool ok = false;       // 해시가 맞고 끝 줄이 있으면 true
};

// 문서(UTF-8)에 있는 기록을 모두 찾아 해시를 다시 구해 확인함
std::vector<RecordCheck> CheckRecords(const std::string& text);

}  // namespace terdoc

#endif  // TERDOC_FILE_COMMAND_RECORD_H_
