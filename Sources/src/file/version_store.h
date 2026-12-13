// 문서 버전 저장소.
// 저장할 때마다 본문을 문서 이름 + ".versions" 폴더에 번호를 붙여(v0001.tdoc)
// 따로 남기고, 목록 파일(index.txt)에 번호, 시각, 글자 수, 본문의 SHA-256을
// 적음. 지난 버전을 읽을 때 해시를 다시 구해 목록과 같은지 확인하므로, 버전
// 파일이 바뀌거나 깨졌으면 알 수 있음. 해시 체인(36번)은 이 목록에 붙임.

#ifndef TERDOC_FILE_VERSION_STORE_H_
#define TERDOC_FILE_VERSION_STORE_H_

#include <cstddef>
#include <string>
#include <vector>

namespace terdoc {

struct VersionInfo {
  int number = 0;         // 1부터 셈
  std::string time;       // 저장한 시각 (예: "2026-12-13 14:15")
  std::size_t chars = 0;  // 본문 글자 수 (줄바꿈 포함)
  std::string hash;       // 본문(UTF-8)의 SHA-256, 16진수 64글자
};

enum class VersionResult {
  kOk,
  kUnchanged,  // 마지막 버전과 본문이 같아 새로 남기지 않음
  kNotFound,   // 그 번호의 버전이 없음
  kDamaged,    // 버전 파일의 해시가 목록과 다름 (바뀌었거나 깨짐)
  kError,      // 읽거나 쓸 수 없음
};

class VersionStore {
 public:
  explicit VersionStore(std::string document_path);

  // 버전을 모아 두는 폴더 (문서 경로 + ".versions")
  const std::string& folder() const { return folder_; }

  // text를 새 버전으로 남김. 남긴 버전은 saved에 넣음.
  // 마지막 버전과 같으면 kUnchanged를 반환하고 saved에 마지막 버전을 넣음
  VersionResult Save(const std::u32string& text, const std::string& time,
                     VersionInfo& saved, std::string& error);

  // 남긴 버전 목록 (오래된 것부터). 아직 없으면 빈 목록으로 true
  bool List(std::vector<VersionInfo>& versions, std::string& error) const;

  // number번 버전의 본문을 읽음. 해시가 목록과 다르면 kDamaged
  VersionResult Load(int number, std::u32string& text,
                     std::string& error) const;

  // number번 버전 파일 경로
  std::string VersionPath(int number) const;

 private:
  std::string IndexPath() const;
  // 목록 전체를 임시 파일에 쓴 뒤 이름을 바꿔 한 번에 바꿈
  bool WriteIndex(const std::vector<VersionInfo>& versions,
                  std::string& error) const;

  std::string folder_;
};

// 본문을 UTF-8로 바꿔 구한 SHA-256 (16진수)
std::string TextHash(const std::u32string& text);

}  // namespace terdoc

#endif  // TERDOC_FILE_VERSION_STORE_H_
