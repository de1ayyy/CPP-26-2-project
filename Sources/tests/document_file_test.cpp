// 문서 저장과 열기를 확인함.

#include <filesystem>
#include <fstream>
#include <string>

#include "file/document_file.h"
#include "test_runner.h"

using terdoc::LoadDocument;
using terdoc::LoadResult;
using terdoc::SaveDocument;

namespace {

// 테스트마다 쓰는 임시 폴더. 만들 때 비우고, 사라질 때 지움.
class TempDir {
 public:
  TempDir()
      : path_(std::filesystem::temp_directory_path() / "terdoc_test_files") {
    std::filesystem::remove_all(path_);
    std::filesystem::create_directories(path_);
  }
  ~TempDir() {
    std::error_code ignored;
    std::filesystem::remove_all(path_, ignored);
  }
  std::string File(const std::string& name) const {
    return (path_ / std::filesystem::u8path(name)).u8string();
  }

 private:
  std::filesystem::path path_;
};

bool Exists(const std::string& path) {
  return std::filesystem::exists(std::filesystem::u8path(path));
}

}  // namespace

TEST(DocumentFile, SavesAndLoadsSameText) {
  TempDir dir;
  const std::string path = dir.File("장애보고서.tdoc");
  const std::u32string text = U"장애 보고서\n장비: web-01\n\n1. 증상";
  std::string error;
  EXPECT_TRUE(SaveDocument(path, text, error));
  EXPECT_FALSE(Exists(path + ".tmp"));  // 임시 파일은 남지 않음

  std::u32string loaded;
  EXPECT_TRUE(LoadDocument(path, loaded) == LoadResult::kOk);
  EXPECT_TRUE(loaded == text);
}

TEST(DocumentFile, OverwritesExistingFile) {
  TempDir dir;
  const std::string path = dir.File("a.tdoc");
  std::string error;
  EXPECT_TRUE(SaveDocument(path, U"처음", error));
  EXPECT_TRUE(SaveDocument(path, U"고친 내용", error));
  std::u32string loaded;
  LoadDocument(path, loaded);
  EXPECT_TRUE(loaded == U"고친 내용");
}

TEST(DocumentFile, ReportsMissingFile) {
  TempDir dir;
  std::u32string text;
  EXPECT_TRUE(LoadDocument(dir.File("없는파일.tdoc"), text) ==
              LoadResult::kNotFound);
}

TEST(DocumentFile, RejectsOtherFormats) {
  TempDir dir;
  const std::string path = dir.File("memo.txt");
  {
    std::ofstream out(std::filesystem::u8path(path));
    out << "그냥 텍스트 파일\n";
  }
  std::u32string text;
  EXPECT_TRUE(LoadDocument(path, text) == LoadResult::kNotDocument);
}

TEST(DocumentFile, ReportsUnwritablePath) {
  TempDir dir;
  const std::string path = dir.File("없는폴더/문서.tdoc");
  std::string error;
  EXPECT_FALSE(SaveDocument(path, U"내용", error));
  EXPECT_FALSE(error.empty());
}
