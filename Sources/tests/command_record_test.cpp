// 명령 결과와 로그 기록 만들기, 문서 안 기록의 변조 검사를 확인함.

#include "file/command_record.h"

#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "file/document_file.h"
#include "file/version_store.h"
#include "test_runner.h"
#include "text/utf8.h"

using terdoc::CheckRecords;
using terdoc::FormatRecord;
using terdoc::RecordCheck;
using terdoc::RecordOutput;
using terdoc::RecordRequest;

namespace {

std::string TempPath(const std::string& name) {
  return (std::filesystem::temp_directory_path() /
          std::filesystem::u8path(name))
      .u8string();
}

bool Contains(const std::string& text, const std::string& part) {
  return text.find(part) != std::string::npos;
}

std::string CommandRecord(const std::string& command,
                          const std::string& output) {
  RecordRequest request;
  request.command = command;
  RecordOutput lines;
  terdoc::SplitOutput(output, lines);
  return FormatRecord(request, "2026-12-15 22:50", lines);
}

std::string Replace(std::string text, const std::string& from,
                    const std::string& to) {
  const std::size_t at = text.find(from);
  if (at != std::string::npos) text.replace(at, from.size(), to);
  return text;
}

}  // namespace

TEST(CommandRecord, ParsesCommandsAndLogRanges) {
  RecordRequest request;
  std::string error;
  EXPECT_TRUE(terdoc::ParseRecordRequest("  df -h | head ", request, error));
  EXPECT_FALSE(request.log);
  EXPECT_EQ(request.command, std::string("df -h | head"));

  EXPECT_TRUE(terdoc::ParseRecordRequest("@로그 폴더/app.log 120-140",
                                         request, error));
  EXPECT_TRUE(request.log);
  EXPECT_EQ(request.path, std::string("로그 폴더/app.log"));
  EXPECT_EQ(request.first, std::size_t{120});
  EXPECT_EQ(request.last, std::size_t{140});

  EXPECT_TRUE(terdoc::ParseRecordRequest("@app.log 7", request, error));
  EXPECT_EQ(request.first, std::size_t{7});
  EXPECT_EQ(request.last, std::size_t{7});

  EXPECT_FALSE(terdoc::ParseRecordRequest("   ", request, error));
  EXPECT_FALSE(terdoc::ParseRecordRequest("@app.log", request, error));
  EXPECT_FALSE(terdoc::ParseRecordRequest("@app.log 9-3", request, error));
  EXPECT_FALSE(terdoc::ParseRecordRequest("@app.log 0-3", request, error));
  EXPECT_FALSE(terdoc::ParseRecordRequest("@app.log a-b", request, error));
}

TEST(CommandRecord, CleansAndLimitsOutput) {
  RecordOutput output;
  terdoc::SplitOutput("a\tb\r\n\x1b[31mred\x1b[0m\n\nend", output);
  EXPECT_EQ(output.total_lines, std::size_t{4});
  EXPECT_EQ(output.lines, (std::vector<std::string>{"a    b", "[31mred[0m",
                                                    "", "end"}));

  std::string many;
  for (int i = 1; i <= 250; ++i) many += std::to_string(i) + "\n";
  terdoc::SplitOutput(many, output);
  EXPECT_EQ(output.total_lines, std::size_t{250});
  EXPECT_EQ(output.lines.size(), terdoc::kMaxRecordLines);
  RecordRequest request;
  request.command = "seq 250";
  EXPECT_TRUE(Contains(FormatRecord(request, "t", output), "| 200/250줄 |"));

  // 제한과 같은 200줄은 모두 넣고 전체 줄 수만 적음
  std::string exact;
  for (int i = 1; i <= 200; ++i) exact += std::to_string(i) + "\n";
  terdoc::SplitOutput(exact, output);
  EXPECT_EQ(output.total_lines, std::size_t{200});
  EXPECT_EQ(output.lines.size(), std::size_t{200});
  EXPECT_EQ(output.lines.back(), std::string("200"));
  request.command = "seq 200";
  const std::string record = FormatRecord(request, "t", output);
  EXPECT_TRUE(Contains(record, "| 200줄 |"));
  EXPECT_FALSE(Contains(record, "200/200"));
}

TEST(CommandRecord, FormatsRecordWithHash) {
  const std::string record = CommandRecord("df -h", "Size Used\n100G 97G\n");
  EXPECT_TRUE(Contains(record,
                       "[명령 기록] 2026-12-15 22:50 | df -h | 종료 0 | "
                       "2줄 | 해시 "));
  EXPECT_TRUE(Contains(record, "\n| Size Used\n| 100G 97G\n[기록 끝]\n"));
  // 출력 줄 앞의 "| "로 줄 처음 정렬 표시(->)가 서식으로 읽히지 않음
  EXPECT_TRUE(Contains(CommandRecord("x", "-> a\n"), "\n| -> a\n"));
}

TEST(CommandRecord, FindsChangedRecords) {
  const std::string first = CommandRecord("df -h", "100G 97G\n");
  const std::string second = CommandRecord("free", "Mem 8G\n\n");
  const std::string text = "증상\n" + first + "중간 글\n" + second;
  std::vector<RecordCheck> checks = CheckRecords(text);
  EXPECT_EQ(checks.size(), std::size_t{2});
  EXPECT_EQ(checks[0].line, std::size_t{2});
  EXPECT_TRUE(checks[0].ok);
  EXPECT_TRUE(checks[1].ok);

  // 출력을 고침, 시각을 고침, 끝 줄을 지움
  checks = CheckRecords(Replace(text, "97G", "17G"));
  EXPECT_FALSE(checks[0].ok);
  EXPECT_TRUE(checks[1].ok);
  checks = CheckRecords(Replace(text, "22:50 | free", "21:50 | free"));
  EXPECT_TRUE(checks[0].ok);
  EXPECT_FALSE(checks[1].ok);
  checks = CheckRecords(Replace(text, "[기록 끝]\n중간", "중간"));
  EXPECT_EQ(checks.size(), std::size_t{2});
  EXPECT_FALSE(checks[0].ok);
  // Windows 줄바꿈으로 바뀌어도 내용이 같으면 맞음
  std::string crlf;
  for (char ch : first) {
    crlf += ch == '\n' ? std::string("\r\n") : std::string(1, ch);
  }
  EXPECT_TRUE(CheckRecords(crlf)[0].ok);
}

TEST(CommandRecord, ReadsOnlyLogRange) {
  const std::string path = TempPath("terdoc_record_test.log");
  {
    std::ofstream out(std::filesystem::u8path(path), std::ios::binary);
    for (int i = 1; i <= 10; ++i) out << "line " << i << "\n";
  }
  std::string record;
  std::string error;
  EXPECT_TRUE(terdoc::MakeRecord("@" + path + " 3-5", "t", record, error));
  EXPECT_TRUE(Contains(record, " 3-5줄 | 3줄 | 해시 "));
  EXPECT_TRUE(Contains(record, "\n| line 3\n| line 4\n| line 5\n[기록 끝]"));
  // 파일 끝을 넘는 구간은 있는 줄까지만 넣고 실제 범위를 적음
  EXPECT_TRUE(terdoc::MakeRecord("@" + path + " 9-20", "t", record, error));
  EXPECT_TRUE(Contains(record, " 9-10줄 | 2줄 |"));
  EXPECT_FALSE(terdoc::MakeRecord("@" + path + " 11-12", "t", record, error));
  EXPECT_TRUE(Contains(error, "10줄뿐임"));
  EXPECT_FALSE(terdoc::MakeRecord("@" + path + ".없음 1", "t", record, error));
  std::filesystem::remove(std::filesystem::u8path(path));
}

TEST(CommandRecord, RunsShellCommand) {
  RecordOutput output;
  std::string error;
  EXPECT_TRUE(terdoc::RunShellCommand("echo hello", output, error));
  EXPECT_EQ(output.lines, std::vector<std::string>{"hello"});
  EXPECT_EQ(output.exit_code, 0);
  // 줄 끝 빈칸은 지움(Windows cmd의 echo는 && 앞 빈칸도 내보냄)
  EXPECT_TRUE(terdoc::RunShellCommand("echo a  && echo b", output, error));
  EXPECT_EQ(output.lines, (std::vector<std::string>{"a", "b"}));
  EXPECT_TRUE(terdoc::RunShellCommand("exit 3", output, error));
  EXPECT_EQ(output.exit_code, 3);
}

TEST(CommandRecord, VerifyCommandChecksRecordsInDocument) {
  const std::string path = TempPath("terdoc_record_verify.tdoc");
  const std::string text = "제목: 디스크\n" + CommandRecord("df", "97%\n");
  std::vector<terdoc::CodePoint> chars = terdoc::DecodeUtf8(text);
  std::string error;
  EXPECT_TRUE(terdoc::SaveDocument(
      path, std::u32string(chars.begin(), chars.end()), error));
  std::ostringstream out;
  std::ostringstream err;
  EXPECT_EQ(terdoc::RunVerifyCommand({path}, out, err), 0);
  EXPECT_TRUE(Contains(out.str(), "명령·로그 기록 1개 모두 맞음"));

  chars = terdoc::DecodeUtf8(Replace(text, "97%", "50%"));
  EXPECT_TRUE(terdoc::SaveDocument(
      path, std::u32string(chars.begin(), chars.end()), error));
  out.str("");
  EXPECT_EQ(terdoc::RunVerifyCommand({path}, out, err), 1);
  EXPECT_TRUE(Contains(out.str(), "2번째 줄 기록이 바뀜"));
  EXPECT_TRUE(Contains(out.str(), "1개 중 1개가 바뀜"));
  std::filesystem::remove(std::filesystem::u8path(path));
}

TEST(CommandRecord, ParsesLogSummaryRequests) {
  RecordRequest request;
  std::string error;
  // #은 로그 요약. 범위가 없으면 파일 전체(last = 0)
  EXPECT_TRUE(terdoc::ParseRecordRequest("#로그 폴더/app.log", request, error));
  EXPECT_TRUE(request.summary);
  EXPECT_TRUE(request.log);
  EXPECT_EQ(request.path, std::string("로그 폴더/app.log"));
  EXPECT_EQ(request.first, std::size_t{1});
  EXPECT_EQ(request.last, std::size_t{0});
  EXPECT_TRUE(terdoc::ParseRecordRequest("#app.log 100-5000", request, error));
  EXPECT_EQ(request.path, std::string("app.log"));
  EXPECT_EQ(request.first, std::size_t{100});
  EXPECT_EQ(request.last, std::size_t{5000});
  EXPECT_FALSE(terdoc::ParseRecordRequest("#app.log 9-3", request, error));
  EXPECT_FALSE(terdoc::ParseRecordRequest("#", request, error));
  // MakeRecord는 요약을 만들지 않음 (log_summary.h의 MakeSummaryRecord)
  std::string record;
  EXPECT_FALSE(terdoc::MakeRecord("#app.log", "t", record, error));
}
