// 편집 성능·메모리 측정을 확인함 (시간 값 자체는 컴퓨터마다 달라 보지 않음).

#include <filesystem>
#include <sstream>
#include <string>
#include <vector>

#include "edit/perf_eval.h"
#include "test_runner.h"
#include "text/utf8.h"

using terdoc::Key;
using terdoc::KeyType;

TEST(PerfEval, RepeatsTextsUntilSize) {
  // "가"는 3바이트, 줄바꿈 1바이트: 가(3) \nab(6) \n가(10)에서 10바이트가 됨
  const std::u32string text = terdoc::RepeatToSize({U"가", U"ab"}, 10);
  EXPECT_TRUE(text == U"가\nab\n가");
  EXPECT_TRUE(terdoc::RepeatToSize({}, 10).empty());
  EXPECT_TRUE(terdoc::RepeatToSize({U""}, 10).empty());
}

TEST(PerfEval, BufferMethodsGiveSameText) {
  const std::u32string text = terdoc::RepeatToSize({U"디스크 가득 참"}, 3000);
  for (bool scattered : {true, false}) {
    const terdoc::BufferResult result =
        terdoc::MeasureBuffer(text, U'가', 500, scattered, 7);
    EXPECT_TRUE(result.same);
    EXPECT_TRUE(result.piece_ms >= 0 && result.string_ms >= 0);
  }
}

TEST(PerfEval, MeasuresEditorKeys) {
  const std::vector<Key> keys = {Key::Char('r'), Key::Char('k'),
                                 Key::Of(KeyType::kDown)};
  const terdoc::EditorResult result = terdoc::MeasureEditor(
      U"제목: 디스크\n증상\n", keys,
      std::filesystem::temp_directory_path().u8string(), "");
  EXPECT_TRUE(result.open_ms > 0);
  EXPECT_TRUE(result.key_max_ms >= result.key_average_ms);
  EXPECT_TRUE(result.peak_mb > 0);
  EXPECT_TRUE(terdoc::PeakMemoryMb() >= result.peak_mb);
}

TEST(PerfEval, CommandNeedsReportFolder) {
  std::ostringstream out;
  std::ostringstream err;
  EXPECT_EQ(terdoc::RunPerfEvalCommand({}, out, err), 1);
  EXPECT_EQ(terdoc::RunPerfEvalCommand({"없는 폴더"}, out, err), 1);
  EXPECT_TRUE(err.str().find("보고서를 읽을 수 없음") != std::string::npos);
}
