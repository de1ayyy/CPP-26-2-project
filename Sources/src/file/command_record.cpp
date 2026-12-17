#include "file/command_record.h"

#include <cstdio>
#include <filesystem>
#include <fstream>

#include "file/sha256.h"
#include "text/utf8.h"

#ifdef _WIN32
#include <windows.h>
#else
#include <sys/wait.h>
#endif

namespace terdoc {
namespace {

constexpr char kCommandMark[] = "[명령 기록] ";
constexpr char kLogMark[] = "[로그 기록] ";
constexpr char kSummaryMark[] = "[로그 요약] ";
constexpr char kEndMark[] = "[기록 끝]";
constexpr char kHashField[] = " | 해시 ";
constexpr std::size_t kHashChars = 16;  // 머리에 적는 해시 앞자리 수
// 셸 명령 출력은 이만큼만 받음 (끝나지 않는 출력으로 메모리가 차지 않게)
constexpr std::size_t kMaxOutputBytes = 256 * 1024;

std::string Trim(const std::string& text) {
  const std::size_t begin = text.find_first_not_of(" \t");
  if (begin == std::string::npos) return "";
  const std::size_t end = text.find_last_not_of(" \t");
  return text.substr(begin, end - begin + 1);
}

bool StartsWith(const std::string& text, const std::string& prefix) {
  return text.compare(0, prefix.size(), prefix) == 0;
}

// 숫자만으로 된 1 이상의 줄 번호를 읽음
bool ParseLineNumber(const std::string& text, std::size_t& number) {
  if (text.empty() || text.size() > 9) return false;
  number = 0;
  for (char ch : text) {
    if (ch < '0' || ch > '9') return false;
    number = number * 10 + static_cast<std::size_t>(ch - '0');
  }
  return number >= 1;
}

}  // namespace

bool IsRecordHead(const std::string& line) {
  return StartsWith(line, kCommandMark) || StartsWith(line, kLogMark) ||
         StartsWith(line, kSummaryMark);
}

bool IsRecordEnd(const std::string& line) { return line == kEndMark; }

// 한 줄을 넣을 수 있는 글자로 다듬음
std::string CleanRecordLine(const std::string& line) {
  std::string out;
  for (CodePoint ch : DecodeUtf8(line)) {
    if (ch == U'\t') {
      out += "    ";
    } else if (ch >= 0x20 && ch != 0x7F) {
      AppendUtf8(ch, out);
    }
  }
  return out;
}

namespace {

std::string CleanLine(const std::string& line) { return CleanRecordLine(line); }

// 기록 본문 줄: 출력 줄 앞에 "| "를 붙여 서식·정렬 표시로 읽히지 않게 함
std::string BodyLine(const std::string& line) {
  return line.empty() ? std::string("|") : "| " + line;
}

std::string RecordHash(const std::string& head,
                       const std::vector<std::string>& body) {
  std::string data = head + "\n";
  for (const std::string& line : body) data += line + "\n";
  return ToHex(Sha256Of(data)).substr(0, kHashChars);
}

#ifdef _WIN32
std::wstring Widen(const std::string& text) {
  if (text.empty()) return L"";
  const int size = MultiByteToWideChar(CP_UTF8, 0, text.data(),
                                       static_cast<int>(text.size()),
                                       nullptr, 0);
  std::wstring wide(static_cast<std::size_t>(size), L'\0');
  MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()),
                      &wide[0], size);
  return wide;
}

// cmd 출력은 콘솔 코드 페이지(한국어 Windows는 CP949)일 수 있어 UTF-8로 바꿈
std::string ToUtf8FromConsole(const std::string& text) {
  if (text.empty()) return text;
  if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(),
                          static_cast<int>(text.size()), nullptr, 0) > 0) {
    return text;  // 이미 올바른 UTF-8
  }
  const int size = MultiByteToWideChar(CP_OEMCP, 0, text.data(),
                                       static_cast<int>(text.size()),
                                       nullptr, 0);
  std::wstring wide(static_cast<std::size_t>(size), L'\0');
  MultiByteToWideChar(CP_OEMCP, 0, text.data(), static_cast<int>(text.size()),
                      &wide[0], size);
  const int bytes = WideCharToMultiByte(CP_UTF8, 0, wide.data(), size,
                                        nullptr, 0, nullptr, nullptr);
  std::string out(static_cast<std::size_t>(bytes), '\0');
  WideCharToMultiByte(CP_UTF8, 0, wide.data(), size, &out[0], bytes, nullptr,
                      nullptr);
  return out;
}
#endif

}  // namespace

bool ParseRecordRequest(const std::string& input, RecordRequest& request,
                        std::string& error) {
  request = RecordRequest();
  const std::string text = Trim(input);
  if (text.empty() || text == "@") {
    error = "실행할 명령이나 @로그파일 시작-끝을 입력함";
    return false;
  }
  if (text[0] != '@' && text[0] != '#') {
    request.command = text;
    return true;
  }
  request.summary = text[0] == '#';
  if (request.summary) {
    // 요약은 범위를 빼면 파일 전체. 마지막 칸이 범위 모양일 때만 범위로 읽음
    const std::size_t space = text.find_last_of(" \t");
    const std::string tail =
        space == std::string::npos ? "" : text.substr(space + 1);
    const bool range_like =
        !tail.empty() &&
        tail.find_first_not_of("0123456789-") == std::string::npos;
    if (!range_like) {
      request.log = true;
      request.path = Trim(text.substr(1));
      request.first = 1;
      request.last = 0;
      if (request.path.empty()) {
        error = "요약할 로그 파일이 없음 (예: #app.log 1-5000)";
        return false;
      }
      return true;
    }
  }
  // 로그 구간: 마지막 빈칸 뒤가 줄 범위, 그 앞이 경로
  const std::size_t space = text.find_last_of(" \t");
  if (space == std::string::npos) {
    error = "줄 범위가 없음 (예: @app.log 120-140)";
    return false;
  }
  request.log = true;
  request.path = Trim(text.substr(1, space - 1));
  const std::string range = text.substr(space + 1);
  const std::size_t dash = range.find('-');
  const bool ok =
      dash == std::string::npos
          ? ParseLineNumber(range, request.first)
          : ParseLineNumber(range.substr(0, dash), request.first) &&
                ParseLineNumber(range.substr(dash + 1), request.last);
  if (dash == std::string::npos) request.last = request.first;
  if (request.path.empty() || !ok || request.first > request.last) {
    error = "로그 구간을 읽을 수 없음 (예: @app.log 120-140): " + text;
    return false;
  }
  return true;
}

void SplitOutput(const std::string& text, RecordOutput& output) {
  output.lines.clear();
  output.total_lines = 0;
  std::size_t begin = 0;
  while (begin < text.size()) {
    std::size_t end = text.find('\n', begin);
    if (end == std::string::npos) end = text.size();
    ++output.total_lines;
    if (output.lines.size() < kMaxRecordLines) {
      output.lines.push_back(CleanLine(text.substr(begin, end - begin)));
    }
    begin = end + 1;
  }
}

bool RunShellCommand(const std::string& command, RecordOutput& output,
                     std::string& error) {
  // 입력은 비워 두고(편집기 키를 가로채지 않게) 오류 출력도 함께 받음
#ifdef _WIN32
  const std::string shell = command + " < NUL 2>&1";
  FILE* pipe = _wpopen(Widen(shell).c_str(), L"rb");
#else
  const std::string shell = "(" + command + ") < /dev/null 2>&1";
  FILE* pipe = popen(shell.c_str(), "r");
#endif
  if (pipe == nullptr) {
    error = "명령을 실행할 수 없음: " + command;
    return false;
  }
  std::string text;
  char buffer[4096];
  std::size_t read = 0;
  while ((read = std::fread(buffer, 1, sizeof(buffer), pipe)) > 0) {
    if (text.size() < kMaxOutputBytes) text.append(buffer, read);
  }
#ifdef _WIN32
  output.exit_code = _pclose(pipe);
  text = ToUtf8FromConsole(text);
#else
  const int status = pclose(pipe);
  output.exit_code = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
#endif
  SplitOutput(text, output);
  // 줄 끝 빈칸은 지움. Windows cmd의 echo는 "echo a < NUL"의 '<' 앞
  // 빈칸까지 내보내므로, 운영체제마다 같은 기록이 되게 함
  for (std::string& line : output.lines) {
    const std::size_t last = line.find_last_not_of(' ');
    line.erase(last == std::string::npos ? 0 : last + 1);
  }
  return true;
}

bool ReadLogLines(const std::string& path, std::size_t first,
                  std::size_t last, RecordOutput& output,
                  std::string& error) {
  std::ifstream in(std::filesystem::u8path(path), std::ios::binary);
  if (!in) {
    error = "로그 파일을 열 수 없음: " + path;
    return false;
  }
  // 한 줄씩 읽고 구간 안의 줄만 모음. 끝 줄을 지나면 더 읽지 않음
  std::string text;
  std::string line;
  std::size_t number = 0;
  while (number < last && std::getline(in, line)) {
    ++number;
    if (number >= first) text += line + "\n";
  }
  if (number < first) {
    error = path + "은 " + std::to_string(number) + "줄뿐임";
    return false;
  }
  SplitOutput(text, output);
  output.exit_code = 0;
  return true;
}

std::string FormatRecord(const RecordRequest& request, const std::string& time,
                         const RecordOutput& output) {
  std::string head = request.log ? kLogMark : kCommandMark;
  head += time + " | ";
  if (request.log) {
    const std::size_t last = request.first + output.total_lines - 1;
    head += CleanLine(request.path) + " " + std::to_string(request.first) +
            "-" + std::to_string(last) + "줄";
  } else {
    head += CleanLine(request.command) + " | 종료 " +
            std::to_string(output.exit_code);
  }
  head += " | ";
  if (output.lines.size() < output.total_lines) {
    head += std::to_string(output.lines.size()) + "/";
  }
  head += std::to_string(output.total_lines) + "줄";

  return SealRecord(head, output.lines);
}

std::string SealRecord(const std::string& head,
                       const std::vector<std::string>& lines) {
  std::vector<std::string> body;
  for (const std::string& line : lines) body.push_back(BodyLine(line));
  std::string record = head + kHashField + RecordHash(head, body) + "\n";
  for (const std::string& line : body) record += line + "\n";
  return record + kEndMark + "\n";
}

bool MakeRecord(const std::string& input, const std::string& time,
                std::string& record, std::string& error) {
  RecordRequest request;
  if (!ParseRecordRequest(input, request, error)) return false;
  if (request.summary) {
    error = "로그 요약은 MakeSummaryRecord로 만듦";
    return false;
  }
  RecordOutput output;
  const bool done =
      request.log
          ? ReadLogLines(request.path, request.first, request.last, output,
                         error)
          : RunShellCommand(request.command, output, error);
  if (!done) return false;
  record = FormatRecord(request, time, output);
  return true;
}

std::vector<RecordCheck> CheckRecords(const std::string& text) {
  std::vector<std::string> lines;
  std::size_t begin = 0;
  while (begin <= text.size()) {
    std::size_t end = text.find('\n', begin);
    if (end == std::string::npos) end = text.size();
    std::string line = text.substr(begin, end - begin);
    if (!line.empty() && line.back() == '\r') line.pop_back();
    lines.push_back(line);
    begin = end + 1;
  }

  std::vector<RecordCheck> checks;
  for (std::size_t i = 0; i < lines.size(); ++i) {
    const std::string& line = lines[i];
    if (!IsRecordHead(line)) continue;
    RecordCheck check;
    check.line = i + 1;
    check.header = line;
    std::vector<std::string> body;
    std::size_t j = i + 1;
    while (j < lines.size() && lines[j] != kEndMark &&
           !IsRecordHead(lines[j])) {
      body.push_back(lines[j]);
      ++j;
    }
    const std::size_t field = line.rfind(kHashField);
    const bool closed = j < lines.size() && lines[j] == kEndMark;
    if (field != std::string::npos && closed) {
      const std::string head = line.substr(0, field);
      const std::string hash = line.substr(field + sizeof(kHashField) - 1);
      check.ok = hash == RecordHash(head, body);
    }
    checks.push_back(check);
    i = closed ? j : j - 1;
  }
  return checks;
}

}  // namespace terdoc
