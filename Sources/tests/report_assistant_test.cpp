// 편집기의 AI 도우미(비슷한 지난 기록 찾기, 인용 글 만들기)를 확인함.

#include <filesystem>
#include <string>
#include <system_error>
#include <vector>

#include "ai/report_assistant.h"
#include "file/document_file.h"
#include "test_runner.h"
#include "text/utf8.h"

using terdoc::ReportAssistant;
using terdoc::SimilarRecord;

namespace {

// 지난 보고서 폴더. 만들 때 비우고, 사라질 때 지움.
class ReportFolder {
 public:
  ReportFolder()
      : path_(std::filesystem::temp_directory_path() /
              "terdoc_assistant_test") {
    std::filesystem::remove_all(path_);
    std::filesystem::create_directories(path_);
  }
  ~ReportFolder() {
    std::error_code ignored;
    std::filesystem::remove_all(path_, ignored);
  }
  std::string path() const { return path_.u8string(); }
  void Write(const std::string& name, const std::string& text) const {
    const std::vector<terdoc::CodePoint> chars = terdoc::DecodeUtf8(text);
    std::string error;
    terdoc::SaveDocument((path_ / std::filesystem::u8path(name)).u8string(),
                         std::u32string(chars.begin(), chars.end()), error);
  }

 private:
  std::filesystem::path path_;
};

}  // namespace

TEST(ReportAssistant, FindsSimilarParagraphsAndSkipsCurrentDocument) {
  ReportFolder folder;
  folder.Write("disk.tdoc",
               "제목: 웹 서버 장애\n\n디스크가 꽉 차서 로그를 쓰지 못함");
  folder.Write("cert.tdoc", "인증서가 만료되어 로그인이 안 됨");
  folder.Write("now.tdoc", "디스크가 꽉 차서 로그를 쓰지 못함");

  ReportAssistant assistant(folder.path(), "now.tdoc");
  std::string error;
  const std::vector<SimilarRecord> records =
      assistant.FindSimilar("디스크가 꽉 참", 3, error);
  EXPECT_EQ(error, std::string(""));
  EXPECT_EQ(records.size(), std::size_t{1});  // 지금 문서와 관계없는 글은 뺌
  if (records.empty()) return;
  EXPECT_EQ(records[0].source, std::string("disk.tdoc"));
  EXPECT_EQ(records[0].paragraph, 2);
  EXPECT_TRUE(records[0].score > 0.0);
  EXPECT_EQ(assistant.indexed_passages(), std::size_t{4});
}

TEST(ReportAssistant, ReportsMissingFolder) {
  ReportAssistant assistant("/없는/폴더/terdoc", "");
  std::string error;
  EXPECT_TRUE(assistant.FindSimilar("디스크", 3, error).empty());
  EXPECT_FALSE(error.empty());
}

TEST(ReportAssistant, QuotesRecordWithSource) {
  SimilarRecord record{"r01.tdoc", 3, "조치\n로그를 지움\n", 1.5};
  EXPECT_EQ(terdoc::QuoteRecord(record),
            std::string("> 조치\n> 로그를 지움\n> (출처: r01.tdoc 3번 문단)"));
}
