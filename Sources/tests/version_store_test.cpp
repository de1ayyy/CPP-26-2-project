// 버전 저장소: 버전 남기기, 목록, 지난 버전 읽기와 해시 확인을 확인함.

#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "file/version_store.h"
#include "test_runner.h"

using terdoc::ChainHash;
using terdoc::FirstChainBreak;
using terdoc::TextHash;
using terdoc::VerifyReport;
using terdoc::VersionInfo;
using terdoc::VersionResult;
using terdoc::VersionState;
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

std::string ReadAll(const std::string& path) {
  std::ifstream in(std::filesystem::u8path(path), std::ios::binary);
  std::ostringstream bytes;
  bytes << in.rdbuf();
  return bytes.str();
}

std::string IndexOf(const VersionStore& store) {
  return (std::filesystem::u8path(store.folder()) / "index.txt").u8string();
}

// 세 버전을 남김
void SaveThree(VersionStore& store) {
  VersionInfo saved;
  std::string error;
  store.Save(U"첫 버전", "2026-12-14 18:00", saved, error);
  store.Save(U"둘째 버전", "2026-12-14 18:05", saved, error);
  store.Save(U"셋째 버전", "2026-12-14 18:10", saved, error);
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
  Overwrite(index, "TERDOC VERSIONS 2\n2\t2026-12-13 14:15\t4\t" +
                       TextHash(U"첫 버전") + "\t" + std::string(64, '0') +
                       "\n");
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

TEST(VersionStore, ChainsEachLineToThePreviousOne) {
  VersionDir dir;
  VersionStore store(dir.document());
  SaveThree(store);
  std::vector<VersionInfo> versions;
  std::string error;
  EXPECT_TRUE(store.List(versions, error));
  EXPECT_EQ(versions.size(), 3u);
  // 첫 줄은 0 64개에서 시작하고, 다음 줄은 앞 줄의 체인 값에 이어 구함
  EXPECT_EQ(versions[0].chain, ChainHash("", versions[0]));
  EXPECT_EQ(versions[0].chain, ChainHash(std::string(64, '0'), versions[0]));
  EXPECT_EQ(versions[1].chain, ChainHash(versions[0].chain, versions[1]));
  EXPECT_EQ(versions[2].chain, ChainHash(versions[1].chain, versions[2]));
  EXPECT_TRUE(versions[1].chain != versions[2].chain);
  EXPECT_EQ(FirstChainBreak(versions), 0);
  // 버전이 하나도 없으면 반복문을 돌지 않고 끊긴 곳도 없음
  EXPECT_EQ(FirstChainBreak({}), 0);
  // 목록 파일의 줄 끝에 체인 값이 적힘
  EXPECT_TRUE(ReadAll(IndexOf(store)).find(versions[2].chain) !=
              std::string::npos);

  // 시각 한 글자만 바꿔도 그 줄부터 체인이 맞지 않음
  versions[1].time = "2026-12-14 18:06";
  EXPECT_EQ(FirstChainBreak(versions), 2);
  VerifyReport report;
  EXPECT_TRUE(store.Verify(report, error));
  EXPECT_TRUE(report.ok());
  EXPECT_EQ(report.checks.size(), 3u);
}

TEST(VersionStore, VerifyFindsWhereIndexOrFileWasChanged) {
  VersionDir dir;
  VersionStore store(dir.document());
  SaveThree(store);
  const std::string original = ReadAll(IndexOf(store));

  // 2번 줄의 해시를 다른 글의 해시로 바꿈 (체인 값은 그대로)
  std::string changed = original;
  const std::string old_hash = TextHash(U"둘째 버전");
  changed.replace(changed.find(old_hash), old_hash.size(),
                  TextHash(U"고친 버전"));
  Overwrite(IndexOf(store), changed);
  VerifyReport report;
  std::string error;
  EXPECT_TRUE(store.Verify(report, error));
  EXPECT_FALSE(report.ok());
  EXPECT_EQ(report.first_broken, 2);
  EXPECT_TRUE(report.checks[0].state == VersionState::kOk);
  EXPECT_TRUE(report.checks[1].state == VersionState::kIndexChanged);
  EXPECT_TRUE(report.checks[2].state == VersionState::kOk);  // 바뀐 곳만 찾음
  // 그 버전과 뒤의 버전은 읽지 않고, 앞의 버전은 읽음
  std::u32string text;
  EXPECT_TRUE(store.Load(1, text, error) == VersionResult::kOk);
  EXPECT_TRUE(store.Load(3, text, error) == VersionResult::kDamaged);
  EXPECT_TRUE(error.find("2번 버전의 목록 줄") != std::string::npos);
  // 체인이 끊긴 목록에는 새 버전을 이어 붙이지 않음
  VersionInfo saved;
  EXPECT_TRUE(store.Save(U"넷째 버전", "2026-12-14 18:15", saved, error) ==
              VersionResult::kError);
  EXPECT_EQ(ReadAll(IndexOf(store)), changed);

  // 목록은 그대로 두고 3번 버전 파일을 바꾸거나 1번 파일을 지움
  Overwrite(IndexOf(store), original);
  Overwrite(store.VersionPath(3), "TERDOC 1\n바꾼 셋째");
  std::filesystem::remove(std::filesystem::u8path(store.VersionPath(1)));
  EXPECT_TRUE(store.Verify(report, error));
  EXPECT_EQ(report.first_broken, 1);
  EXPECT_TRUE(report.checks[0].state == VersionState::kFileMissing);
  EXPECT_TRUE(report.checks[1].state == VersionState::kOk);
  EXPECT_TRUE(report.checks[2].state == VersionState::kFileChanged);
  // 검증 결과를 보일 때 쓰는 이름
  EXPECT_EQ(std::string(terdoc::StateName(report.checks[0].state)),
            std::string("파일 없음"));
  EXPECT_EQ(std::string(terdoc::StateName(report.checks[1].state)),
            std::string("맞음"));
  EXPECT_EQ(std::string(terdoc::StateName(report.checks[2].state)),
            std::string("파일이 바뀜"));
  EXPECT_EQ(std::string(terdoc::StateName(VersionState::kIndexChanged)),
            std::string("목록이 바뀜"));
  // 문서 파일이 아니게 된 버전은 읽지 않음
  Overwrite(store.VersionPath(2), "문서가 아님");
  std::u32string damaged;
  EXPECT_TRUE(store.Load(2, damaged, error) == VersionResult::kDamaged);
  EXPECT_TRUE(error.find("2번 버전") != std::string::npos);

  // 가운데 줄을 지우면 번호가 이어지지 않아 목록을 읽지 않음
  const std::size_t second = original.find("\n2\t");
  const std::size_t third = original.find("\n3\t");
  Overwrite(IndexOf(store),
            original.substr(0, second) + original.substr(third));
  EXPECT_FALSE(store.Verify(report, error));
}

TEST(VersionStore, ReadsFirstFormatAndVerifyCommandReports) {
  VersionDir dir;
  VersionStore store(dir.document());
  VersionInfo saved;
  std::string error;
  store.Save(U"첫 버전", "2026-12-13 14:15", saved, error);
  // 34번에서 쓰던 1판 목록 (체인 칸 없음)도 읽고, 체인 값을 구해 채움
  Overwrite(IndexOf(store), "TERDOC VERSIONS 1\n1\t2026-12-13 14:15\t4\t" +
                                TextHash(U"첫 버전") + "\n");
  std::vector<VersionInfo> versions;
  EXPECT_TRUE(store.List(versions, error));
  EXPECT_EQ(versions.size(), 1u);
  EXPECT_EQ(versions[0].chain, ChainHash("", versions[0]));
  // 다음 저장에서 2판으로 바꿔 씀
  EXPECT_TRUE(store.Save(U"둘째 버전", "2026-12-14 18:00", saved, error) ==
              VersionResult::kOk);
  EXPECT_EQ(ReadAll(IndexOf(store)).rfind("TERDOC VERSIONS 2\n", 0), 0u);

  std::ostringstream out;
  std::ostringstream err;
  EXPECT_EQ(terdoc::RunVerifyCommand({dir.document()}, out, err), 0);
  EXPECT_TRUE(out.str().find("1번  2026-12-13 14:15  4자") !=
              std::string::npos);
  EXPECT_TRUE(out.str().find("버전 2개 모두 맞음") != std::string::npos);

  Overwrite(store.VersionPath(2), "TERDOC 1\n바꾼 둘째");
  out.str("");
  EXPECT_EQ(terdoc::RunVerifyCommand({dir.document()}, out, err), 1);
  EXPECT_TRUE(out.str().find("파일이 바뀜") != std::string::npos);
  EXPECT_TRUE(out.str().find("2번 버전부터 맞지 않음") != std::string::npos);
  // 인자가 틀리면 사용법
  EXPECT_EQ(terdoc::RunVerifyCommand({}, out, err), 1);
  EXPECT_TRUE(err.str().find("사용법") != std::string::npos);
}
