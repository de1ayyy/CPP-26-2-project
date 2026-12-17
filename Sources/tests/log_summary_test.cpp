// 로그 요약(새로 나옴, 급증, 오류 수준)과 [로그 요약] 기록을 확인함.

#include "ai/log_summary.h"

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "file/command_record.h"
#include "test_runner.h"

using terdoc::LogFinding;
using terdoc::LogSummary;

namespace {

bool Contains(const std::string& text, const std::string& part) {
  return text.find(part) != std::string::npos;
}

std::string TempPath(const std::string& name) {
  return (std::filesystem::temp_directory_path() /
          std::filesystem::u8path(name))
      .u8string();
}

// 앞 절반은 평소 줄, 뒤 절반에 디스크 오류가 새로 나오고 경보가 늘어나는 로그
std::vector<std::string> DiskFullLog() {
  std::vector<std::string> lines;
  for (int i = 0; i < 20; ++i) {
    lines.push_back("02:0" + std::to_string(i % 10) + " GET /api/" +
                    std::to_string(i) + " 200");
    if (i == 5) lines.push_back("02:05 Disk /var usage 91% over threshold");
  }
  for (int i = 0; i < 20; ++i) {
    if (i % 2 == 0) {
      lines.push_back("02:1" + std::to_string(i % 10) +
                      " write() failed (28: No space left on device)");
    } else if (i % 4 == 1) {
      lines.push_back("02:1" + std::to_string(i % 10) +
                      " Disk /var usage 99% over threshold");
    } else {
      lines.push_back("02:1" + std::to_string(i % 10) + " GET /api/" +
                      std::to_string(i) + " 200");
    }
  }
  return lines;
}

}  // namespace

TEST(LogSummary, FindsNewSurgingAndFrequentGroups) {
  const LogSummary summary = terdoc::SummarizeLog(DiskFullLog(), 101);
  EXPECT_EQ(summary.lines, std::size_t{41});
  EXPECT_EQ(summary.groups, std::size_t{3});
  EXPECT_EQ(summary.items.size(), std::size_t{3});
  // 뒤 절반에만 있는 오류가 먼저
  EXPECT_TRUE(summary.items[0].finding == LogFinding::kNew);
  EXPECT_EQ(summary.items[0].count, std::size_t{10});
  EXPECT_EQ(summary.items[0].first_line, std::size_t{122});  // 101 + 21
  EXPECT_TRUE(Contains(summary.items[0].pattern, "No space left on device"));
  // 앞 1건 → 뒤 5건: 5배, 5건 이상이라 급증
  EXPECT_TRUE(summary.items[1].finding == LogFinding::kSurge);
  EXPECT_EQ(terdoc::FindingLabel(summary.items[1]), std::string("급증 ×5"));
  // 눈여겨볼 묶음이 3개보다 적어 건수가 많은 묶음으로 채움
  EXPECT_TRUE(summary.items[2].finding == LogFinding::kFrequent);
  EXPECT_EQ(terdoc::FindingLabel(summary.items[2]), std::string("많음"));
}

TEST(LogSummary, SurgeNeedsRatioAndMinimumCount) {
  // 앞 2건 → 뒤 5건: 3배가 안 되어 급증이 아님
  std::vector<std::string> lines;
  for (int i = 0; i < 10; ++i) {
    const bool early = i < 5;
    const bool alarm = early ? i < 2 : true;
    lines.push_back(alarm ? "alarm level " + std::to_string(i)
                          : "heartbeat " + std::to_string(i));
  }
  LogSummary summary = terdoc::SummarizeLog(lines);
  for (const terdoc::LogSummaryItem& item : summary.items) {
    EXPECT_TRUE(item.finding != LogFinding::kSurge);
  }
  // 앞 1건 → 뒤 4건: 4배지만 5건이 안 되어 급증이 아님
  lines = {"tick 1", "alarm 1", "tick 2", "tick 3", "alarm 2",
           "alarm 3", "alarm 4", "alarm 5"};
  summary = terdoc::SummarizeLog(lines);
  for (const terdoc::LogSummaryItem& item : summary.items) {
    EXPECT_TRUE(item.finding != LogFinding::kSurge);
  }
}

TEST(LogSummary, MarksErrorWordsAndBuildsQuery) {
  std::vector<std::string> lines;
  for (int i = 0; i < 6; ++i) {
    lines.push_back("job " + std::to_string(i) + " ok");
    lines.push_back("[ERROR] worker " + std::to_string(i) + " exited");
  }
  const LogSummary summary = terdoc::SummarizeLog(lines);
  EXPECT_TRUE(summary.items[0].finding == LogFinding::kError);
  EXPECT_TRUE(Contains(summary.items[0].pattern, "[ERROR] worker"));
  // 질의에는 <*>와 "많음" 묶음을 빼고 눈여겨볼 묶음의 낱말만 넣음
  EXPECT_EQ(terdoc::SummaryQuery(summary),
            std::string("[ERROR] worker exited"));
  EXPECT_TRUE(terdoc::SummarizeLog({}).items.empty());
}

TEST(LogSummary, RecordHasHashAndIsChecked) {
  const LogSummary summary = terdoc::SummarizeLog(DiskFullLog(), 1);
  const std::string record = terdoc::FormatSummaryRecord(
      "app.log", 1, 41, "2026-12-18 02:14", summary);
  EXPECT_TRUE(Contains(record,
                       "[로그 요약] 2026-12-18 02:14 | app.log 1-41줄 | "
                       "묶음 3개 | 해시 "));
  // 줄 앞의 시각(<*>)은 빼고 적음
  EXPECT_TRUE(Contains(record,
                       "\n| 새로 나옴 | 10건 | 22줄부터 | write() failed "
                       "<*> No space left on device)\n"));
  EXPECT_TRUE(Contains(record, "\n[기록 끝]\n"));
  std::vector<terdoc::RecordCheck> checks = terdoc::CheckRecords(record);
  EXPECT_EQ(checks.size(), std::size_t{1});
  EXPECT_TRUE(checks[0].ok);
  // 건수를 고치면 변조로 찾음
  std::string changed = record;
  changed.replace(changed.find("10건"), 4, "1건");
  checks = terdoc::CheckRecords(changed);
  EXPECT_FALSE(checks[0].ok);
}

TEST(LogSummary, ReadsLogFileRange) {
  const std::string path = TempPath("terdoc_summary_test.log");
  {
    std::ofstream out(std::filesystem::u8path(path), std::ios::binary);
    for (const std::string& line : DiskFullLog()) out << line << "\n";
  }
  std::string record;
  std::string error;
  // 범위가 없으면 파일 전체
  EXPECT_TRUE(terdoc::MakeSummaryRecord("#" + path, "t", record, error));
  EXPECT_TRUE(Contains(record, " 1-41줄 | 묶음 3개 |"));
  // 앞 20줄만 고르면 오류가 없음
  EXPECT_TRUE(terdoc::MakeSummaryRecord("#" + path + " 1-20", "t", record,
                                        error));
  EXPECT_TRUE(Contains(record, " 1-20줄 |"));
  EXPECT_FALSE(Contains(record, "No space"));
  // 파일보다 긴 범위는 있는 줄까지
  EXPECT_TRUE(terdoc::MakeSummaryRecord("#" + path + " 30-999", "t", record,
                                        error));
  EXPECT_TRUE(Contains(record, " 30-41줄 |"));
  EXPECT_FALSE(terdoc::MakeSummaryRecord("#" + path + " 50-60", "t", record,
                                         error));
  EXPECT_TRUE(Contains(error, "41줄뿐임"));
  EXPECT_FALSE(terdoc::MakeSummaryRecord("#" + path + ".없음", "t", record,
                                         error));
  EXPECT_TRUE(Contains(error, "열 수 없음"));
  // @ 입력은 요약이 아님
  EXPECT_FALSE(terdoc::MakeSummaryRecord("@" + path + " 1-2", "t", record,
                                         error));
  std::filesystem::remove(std::filesystem::u8path(path));
}
