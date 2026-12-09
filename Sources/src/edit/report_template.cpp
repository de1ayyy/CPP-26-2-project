#include "edit/report_template.h"

#ifdef _WIN32
#include <windows.h>
#else
#include <unistd.h>
#endif

namespace terdoc {
namespace {

constexpr char kSections[] = "증상\n\n\n원인\n\n\n조치\n\n\n재발 방지\n";

}  // namespace

std::string FormatReportTime(const std::tm& time) {
  char buffer[32];
  const std::size_t size =
      std::strftime(buffer, sizeof(buffer), "%Y-%m-%d %H:%M", &time);
  return std::string(buffer, size);
}

std::string CurrentReportTime() {
  const std::time_t now = std::time(nullptr);
  std::tm local = {};
#ifdef _WIN32
  localtime_s(&local, &now);
#else
  localtime_r(&now, &local);
#endif
  return FormatReportTime(local);
}

std::string HostName() {
  std::string name;
#ifdef _WIN32
  wchar_t wide[MAX_COMPUTERNAME_LENGTH + 1];
  DWORD length = MAX_COMPUTERNAME_LENGTH + 1;
  if (!GetComputerNameW(wide, &length)) return "";
  const int size = WideCharToMultiByte(CP_UTF8, 0, wide, int(length), nullptr,
                                       0, nullptr, nullptr);
  if (size <= 0) return "";
  name.resize(size);
  WideCharToMultiByte(CP_UTF8, 0, wide, int(length), &name[0], size, nullptr,
                      nullptr);
#else
  char buffer[256] = {};
  if (gethostname(buffer, sizeof(buffer) - 1) != 0) return "";
  name = buffer;
#endif
  const std::size_t dot = name.find('.');
  if (dot != std::string::npos) name.erase(dot);
  return name;
}

std::string ReportTypeValue(const TypeGuess& guess) {
  if (guess.first.empty()) return "";
  if (guess.decided || guess.second.empty()) return guess.first;
  return "미정(후보 " + guess.first + "·" + guess.second + ")";
}

std::string ReportHeader(const ReportFields& fields) {
  return "제목: \n"
         "일시: " + fields.time + " ~ \n"
         "장비: " + fields.host + "\n"
         "유형: " + fields.type + "\n"
         "영향: \n\n";
}

std::string ReportTemplate(const ReportFields& fields) {
  return ReportHeader(fields) + kSections;
}

bool FindHeaderField(const std::u32string& text, const std::u32string& name,
                     std::size_t& begin, std::size_t& end) {
  const std::u32string prefix = name + U":";
  std::size_t line = 0;
  while (line < text.size()) {
    std::size_t line_end = text.find(U'\n', line);
    if (line_end == std::u32string::npos) line_end = text.size();
    if (line_end == line) return false;  // 빈 줄: 머리 문단이 끝남
    if (text.compare(line, prefix.size(), prefix) == 0) {
      begin = line + prefix.size();
      if (begin < line_end && text[begin] == U' ') ++begin;
      end = line_end;
      return true;
    }
    line = line_end + 1;
  }
  return false;
}

}  // namespace terdoc
