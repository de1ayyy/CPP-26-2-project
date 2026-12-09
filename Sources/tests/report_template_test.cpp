// 장애 보고서 양식(시각, 장비 이름, 유형 칸)을 확인함.

#include <ctime>
#include <string>

#include "ai/type_guesser.h"
#include "edit/report_template.h"
#include "test_runner.h"

using terdoc::FindHeaderField;
using terdoc::ReportFields;
using terdoc::ReportTypeValue;
using terdoc::TypeGuess;

TEST(ReportTemplate, FormatsTimeAsDateAndMinutes) {
  std::tm time = {};
  time.tm_year = 2026 - 1900;
  time.tm_mon = 11;  // 12월
  time.tm_mday = 9;
  time.tm_hour = 8;
  time.tm_min = 5;
  EXPECT_EQ(terdoc::FormatReportTime(time), std::string("2026-12-09 08:05"));
  // 지금 시각도 같은 형식 (YYYY-MM-DD HH:MM, 16자)
  const std::string now = terdoc::CurrentReportTime();
  EXPECT_EQ(now.size(), std::size_t(16));
  EXPECT_EQ(now[4], '-');
  EXPECT_EQ(now[10], ' ');
  EXPECT_EQ(now[13], ':');
}

TEST(ReportTemplate, HostNameHasNoDomain) {
  const std::string host = terdoc::HostName();
  EXPECT_FALSE(host.empty());
  EXPECT_EQ(host.find('.'), std::string::npos);
}

TEST(ReportTemplate, TypeValueShowsCandidatesBelowHalf) {
  TypeGuess guess;
  EXPECT_EQ(ReportTypeValue(guess), std::string(""));  // 결과 없음
  guess.first = "디스크";
  guess.first_probability = 0.83;
  guess.second = "메모리";
  guess.second_probability = 0.1;
  guess.decided = true;
  EXPECT_EQ(ReportTypeValue(guess), std::string("디스크"));
  guess.decided = false;
  EXPECT_EQ(ReportTypeValue(guess), std::string("미정(후보 디스크·메모리)"));
}

TEST(ReportTemplate, BuildsHeaderAndSections) {
  const ReportFields fields = {"2026-12-09 20:26", "web-03", "디스크"};
  const std::string header = terdoc::ReportHeader(fields);
  EXPECT_EQ(header, std::string("제목: \n"
                                "일시: 2026-12-09 20:26 ~ \n"
                                "장비: web-03\n"
                                "유형: 디스크\n"
                                "영향: \n\n"));
  const std::string full = terdoc::ReportTemplate(fields);
  EXPECT_EQ(full.compare(0, header.size(), header), 0);
  EXPECT_TRUE(full.find("\n증상\n") != std::string::npos);
  EXPECT_TRUE(full.find("\n\n원인\n") != std::string::npos);
  EXPECT_TRUE(full.find("\n\n조치\n") != std::string::npos);
  EXPECT_TRUE(full.find("\n\n재발 방지\n") != std::string::npos);
}

TEST(ReportTemplate, FindsFieldOnlyInFirstParagraph) {
  const std::u32string text = U"제목: 디스크\n유형: 메모리\n\n유형: 본문";
  std::size_t begin = 0;
  std::size_t end = 0;
  EXPECT_TRUE(FindHeaderField(text, U"유형", begin, end));
  EXPECT_TRUE(text.substr(begin, end - begin) == U"메모리");
  EXPECT_TRUE(FindHeaderField(U"유형:", U"유형", begin, end));  // 빈 값
  EXPECT_EQ(begin, end);
  // 빈 줄 뒤(본문)의 줄은 머리로 보지 않음
  EXPECT_FALSE(FindHeaderField(U"증상\n\n유형: 디스크", U"유형", begin, end));
  EXPECT_FALSE(FindHeaderField(U"", U"유형", begin, end));
}
