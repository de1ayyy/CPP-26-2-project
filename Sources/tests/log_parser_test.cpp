// 로그 파서(Drain), 비교 기준, 묶음 정확도, CSV 읽기를 확인함.

#include "ai/log_parser.h"

#include <string>
#include <vector>

#include "test_runner.h"

using terdoc::LogParser;

TEST(LogParser, SplitsAndMasksTokens) {
  const std::vector<std::string> tokens =
      terdoc::SplitLogTokens("  Received\tblock blk_3887  of size 67108864 ");
  EXPECT_EQ(tokens.size(), std::size_t{6});
  EXPECT_EQ(tokens[0], std::string("Received"));
  EXPECT_EQ(tokens[2], std::string("blk_3887"));
  // 숫자가 든 토큰만 <*>로 바꿈 (번호, IP 주소, 16진수, 시각)
  EXPECT_EQ(terdoc::MaskLogToken("blk_3887"), std::string("<*>"));
  EXPECT_EQ(terdoc::MaskLogToken("10.0.3.4:50010"), std::string("<*>"));
  EXPECT_EQ(terdoc::MaskLogToken("0x1f"), std::string("<*>"));
  EXPECT_EQ(terdoc::MaskLogToken("02:10:03"), std::string("<*>"));
  EXPECT_EQ(terdoc::MaskLogToken("failed"), std::string("failed"));
  EXPECT_EQ(terdoc::MaskLogToken("디스크"), std::string("디스크"));
  EXPECT_TRUE(terdoc::SplitLogTokens(" \t ").empty());
}

TEST(LogParser, GroupsLinesThatDifferOnlyInNumbers) {
  LogParser parser;
  const std::size_t a = parser.Add("PacketResponder 1 for block blk_38 done");
  const std::size_t b = parser.Add("PacketResponder 0 for block blk_69 done");
  EXPECT_EQ(a, b);
  EXPECT_EQ(parser.groups().size(), std::size_t{1});
  EXPECT_EQ(parser.groups()[a].count, std::size_t{2});
  EXPECT_EQ(parser.Template(a),
            std::string("PacketResponder <*> for block <*> done"));
  // 빈 줄은 묶지 않음
  EXPECT_EQ(parser.Add("   "), LogParser::npos);
  EXPECT_EQ(parser.groups().size(), std::size_t{1});
}

TEST(LogParser, MergesSimilarLinesAndMarksDifferentTokens) {
  LogParser parser;
  // 숫자가 없는 바뀌는 값(사용자 이름)도 다른 자리가 적으면 같은 묶음
  const std::size_t a = parser.Add("session opened for user root by cron");
  const std::size_t b = parser.Add("session opened for user deploy by cron");
  EXPECT_EQ(a, b);
  EXPECT_EQ(parser.Template(a),
            std::string("session opened for user <*> by cron"));
}

TEST(LogParser, SimilarityBoundaryDecidesNewGroup) {
  // 앞 토큰 2개(트리)가 같고 나머지 4자리를 비교함. 기준 0.5
  {
    LogParser parser;
    const std::size_t a = parser.Add("disk check a b c d");
    // 6자리 중 4자리 같음(0.67) → 같은 묶음
    EXPECT_EQ(parser.Add("disk check a b x y"), a);
  }
  {
    LogParser parser;
    const std::size_t a = parser.Add("disk check a b c d");
    // 6자리 중 3자리 같음(0.5, 기준과 같음) → 같은 묶음
    EXPECT_EQ(parser.Add("disk check a x y z"), a);
  }
  {
    LogParser parser;
    const std::size_t a = parser.Add("disk check a b c d");
    // 6자리 중 2자리 같음(0.33, 기준 아래) → 새 묶음
    EXPECT_TRUE(parser.Add("disk check w x y z") != a);
    EXPECT_EQ(parser.groups().size(), std::size_t{2});
  }
  {
    // 숫자로 가린 자리(시각, 번호)는 비율에서 뺌: 가리지 않은 3자리가 모두 달라
    // 앞의 <*>가 같아도 새 묶음
    LogParser parser;
    const std::size_t a = parser.Add("<*> <*> GET /api x 200");
    EXPECT_TRUE(parser.Add("1 2 CRON (root) CMD 7") != a);
  }
}

TEST(LogParser, SeparatesByTokenCountAndFirstTokens) {
  LogParser parser;
  const std::size_t a = parser.Add("Connection closed by peer");
  // 토큰 수가 다르면 다른 묶음
  EXPECT_TRUE(parser.Add("Connection closed by peer again") != a);
  // 첫 토큰이 다르면(트리의 다른 가지) 나머지가 같아도 다른 묶음
  EXPECT_TRUE(parser.Add("Session closed by peer") != a);
  EXPECT_EQ(parser.groups().size(), std::size_t{3});
}

TEST(LogParser, SendsNewTokensToWildcardChildWhenFull) {
  // 자식 수 한도 2: 세 번째 첫 토큰부터는 <*> 가지로 모임
  LogParser parser(0.5, 4, 2);
  parser.Add("alpha started ok");
  parser.Add("beta started ok");
  const std::size_t c = parser.Add("gamma started ok");
  const std::size_t d = parser.Add("delta started ok");
  EXPECT_EQ(c, d);
  EXPECT_EQ(parser.Template(c), std::string("<*> started ok"));
}

TEST(LogParser, BaselineGroupsByMaskedText) {
  const std::vector<std::size_t> groups = terdoc::GroupByMaskedText(
      {"open file 1", "open file 2", "session for root",
       "session for deploy"});
  EXPECT_EQ(groups[0], groups[1]);
  // 숫자가 없는 값은 가리지 않으므로 다른 묶음이 됨
  EXPECT_TRUE(groups[2] != groups[3]);
}

TEST(LogParser, GroupingAccuracyNeedsExactSameMembers) {
  const std::vector<std::string> truth = {"E1", "E1", "E2", "E2", "E3"};
  // 모두 정답과 같음
  EXPECT_NEAR(terdoc::GroupingAccuracy(truth, {0, 0, 1, 1, 2}), 1.0, 1e-9);
  // E2를 둘로 나눔: E2의 2줄이 틀림
  EXPECT_NEAR(terdoc::GroupingAccuracy(truth, {0, 0, 1, 3, 2}), 0.6, 1e-9);
  // E2와 E3를 합침: 3줄이 틀림
  EXPECT_NEAR(terdoc::GroupingAccuracy(truth, {0, 0, 1, 1, 1}), 0.4, 1e-9);
  EXPECT_NEAR(terdoc::GroupingAccuracy({}, {}), 0.0, 1e-9);
}

TEST(LogParser, ParsesQuotedCsv) {
  const std::vector<std::vector<std::string>> rows = terdoc::ParseCsv(
      "LineId,Content,EventId\r\n"
      "1,\"a, b\",E1\n"
      "2,\"say \"\"hi\"\"\",E2\n"
      "3,\"two\nlines\",E3");
  EXPECT_EQ(rows.size(), std::size_t{4});
  EXPECT_EQ(rows[0][1], std::string("Content"));
  EXPECT_EQ(rows[1][1], std::string("a, b"));
  EXPECT_EQ(rows[2][1], std::string("say \"hi\""));
  EXPECT_EQ(rows[3][1], std::string("two\nlines"));
  EXPECT_EQ(rows[3][2], std::string("E3"));
}
