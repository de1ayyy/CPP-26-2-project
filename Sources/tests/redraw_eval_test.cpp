// 화면 부분 갱신 전송량 측정을 확인함.

#include <filesystem>
#include <sstream>
#include <string>
#include <vector>

#include "edit/redraw_eval.h"
#include "test_runner.h"

using terdoc::Key;
using terdoc::KeyType;

TEST(RedrawEval, SecondPassSendsLessAndDrawsSameScreen) {
  terdoc::RedrawCase test;
  test.name = "줄 끝에 입력";
  for (int i = 1; i <= 30; ++i) {
    test.text += U"장애 보고서 ";
    test.text += static_cast<char32_t>(U'0' + i % 10);
    test.text += U"번 줄\n";
  }
  test.setup = {Key::Of(KeyType::kDown), Key::Of(KeyType::kEnd)};
  for (char c : std::string("elxmzmrk")) test.keys.push_back(Key::Char(c));
  for (int i = 0; i < 20; ++i) test.keys.push_back(Key::Of(KeyType::kDown));
  const std::vector<terdoc::RedrawResult> results = terdoc::MeasureRedraw(
      test, {10, 40}, std::filesystem::temp_directory_path().u8string());
  EXPECT_EQ(results.size(), std::size_t(5));
  // 전체 > 1차 > 2차, 2차는 두 방법 각각보다도 적음
  EXPECT_TRUE(results[1].bytes < results[0].bytes);
  EXPECT_TRUE(results[4].bytes < results[1].bytes);
  EXPECT_TRUE(results[4].bytes < results[2].bytes);
  EXPECT_TRUE(results[4].bytes < results[3].bytes);
  EXPECT_EQ(results[2].mismatches, 0);
  EXPECT_EQ(results[4].mismatches, 0);
}

TEST(RedrawEval, CommandNeedsReportFolder) {
  std::ostringstream out;
  std::ostringstream err;
  EXPECT_EQ(terdoc::RunRedrawEvalCommand({}, out, err), 1);
  EXPECT_TRUE(err.str().find("사용법") != std::string::npos);
  EXPECT_EQ(terdoc::RunRedrawEvalCommand({"없는 폴더"}, out, err), 1);
}

TEST(RedrawEval, CommandMeasuresExampleReports) {
  // 예시 보고서로 7가지 상황을 재고, 2차가 전체 다시 그리기와 같은 화면을 그림
  std::ostringstream out;
  std::ostringstream err;
  EXPECT_EQ(terdoc::RunRedrawEvalCommand({"data/reports"}, out, err), 0);
  const std::string text = out.str();
  EXPECT_TRUE(text.find("줄 끝에 한글 입력") != std::string::npos);
  EXPECT_TRUE(text.find("모든 상황") != std::string::npos);
  EXPECT_TRUE(text.find("글자 단위 0") != std::string::npos);
  EXPECT_TRUE(text.find("2차 0") != std::string::npos);
}
