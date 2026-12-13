// 버전 저장소: 버전 남기기, 목록, 지난 버전 읽기와 해시 확인을 확인함.

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "file/version_store.h"
#include "test_runner.h"

using terdoc::TextHash;
using terdoc::VersionInfo;
using terdoc::VersionResult;
using terdoc::VersionStore;

namespace {

// 테스트용 문서 경로. 만들 때와 사라질 때 버전 폴더를 지움
class VersionDir {
 public:
  VersionDir()
      : document_((std::filesystem::temp_directory_path() /
                   std::filesystem::u8path("terdoc_버전_테스트.tdoc"))
                      .u8string()) {
    Clear();
  }
  ~VersionDir() { Clear(); }
  const std::string& document() const { return document_; }

 private:
  void Clear() {
    std::error_code ignored;
    std::filesystem::remove_all(std::filesystem::u8path(document_ +
                                                        ".versions"),
                                ignored);
  }
  std::string document_;
};

void Overwrite(const std::string& path, const std::string& bytes) {
  std::ofstream out(std::filesystem::u8path(path),
                    std::ios::binary | std::ios::trunc);
  out << bytes;
}

}  // namespace

TEST(VersionStore, SavesNumberedVersionsAndSkipsSameText) {
  VersionDir dir;
  VersionStore store(dir.document());
  std::vector<VersionInfo> versions;
  std::string error;
  EXPECT_TRUE(store.List(versions, error));  // 아직 버전이 없음
  EXPECT_EQ(versions.size(), 0u);

  VersionInfo saved;
  EXPECT_TRUE(store.Save(U"장애 보고서", "2026-12-13 14:15", saved, error) ==
              VersionResult::kOk);
  EXPECT_EQ(saved.number, 1);
  EXPECT_EQ(saved.chars, 6u);
  EXPECT_EQ(saved.hash, TextHash(U"장애 보고서"));
  // 본문이 같으면 새 버전을 만들지 않음
  EXPECT_TRUE(store.Save(U"장애 보고서", "2026-12-13 14:16", saved, error) ==
              VersionResult::kUnchanged);
  EXPECT_EQ(saved.number, 1);
  EXPECT_TRUE(store.Save(U"장애 보고서\n원인: 디스크", "2026-12-13 14:20",
                         saved, error) == VersionResult::kOk);
  EXPECT_EQ(saved.number, 2);

  EXPECT_TRUE(store.List(versions, error));
  EXPECT_EQ(versions.size(), 2u);
  EXPECT_EQ(versions[0].time, std::string("2026-12-13 14:15"));
  EXPECT_EQ(versions[1].time, std::string("2026-12-13 14:20"));
  EXPECT_EQ(versions[1].chars, 14u);
  EXPECT_TRUE(std::filesystem::exists(
      std::filesystem::u8path(store.VersionPath(2))));
}

TEST(VersionStore, LoadsOldVersionAndChecksHash) {
  VersionDir dir;
  VersionStore store(dir.document());
  VersionInfo saved;
  std::string error;
  store.Save(U"첫 버전", "2026-12-13 14:15", saved, error);
  store.Save(U"둘째 버전", "2026-12-13 14:16", saved, error);

  std::u32string text;
  EXPECT_TRUE(store.Load(1, text, error) == VersionResult::kOk);
  EXPECT_TRUE(text == U"첫 버전");
  EXPECT_TRUE(store.Load(3, text, error) == VersionResult::kNotFound);
  EXPECT_TRUE(store.Load(0, text, error) == VersionResult::kNotFound);

  // 버전 파일을 바꾸면 해시가 달라 읽지 않음
  Overwrite(store.VersionPath(1), "TERDOC 1\n고친 버전");
  text = U"그대로";
  EXPECT_TRUE(store.Load(1, text, error) == VersionResult::kDamaged);
  EXPECT_TRUE(text == U"그대로");
  EXPECT_TRUE(error.find("해시") != std::string::npos);
  // 버전 파일이 없어도 깨진 것으로 봄
  std::filesystem::remove(std::filesystem::u8path(store.VersionPath(2)));
  EXPECT_TRUE(store.Load(2, text, error) == VersionResult::kDamaged);
}

TEST(VersionStore, RejectsBrokenIndex) {
  VersionDir dir;
  VersionStore store(dir.document());
  VersionInfo saved;
  std::string error;
  store.Save(U"첫 버전", "2026-12-13 14:15", saved, error);
  const std::string index =
      (std::filesystem::u8path(store.folder()) / "index.txt").u8string();

  // 번호를 건너뛴 목록
  Overwrite(index, "TERDOC VERSIONS 1\n2\t2026-12-13 14:15\t4\t" +
                       TextHash(U"첫 버전") + "\n");
  std::vector<VersionInfo> versions;
  error.clear();
  EXPECT_FALSE(store.List(versions, error));
  EXPECT_FALSE(error.empty());
  // 목록을 읽을 수 없으면 새 버전도 남기지 않음 (덮어쓰지 않음)
  EXPECT_TRUE(store.Save(U"새 글", "2026-12-13 14:16", saved, error) ==
              VersionResult::kError);
  // 다른 형식의 파일
  Overwrite(index, "hello\n");
  EXPECT_FALSE(store.List(versions, error));
}
