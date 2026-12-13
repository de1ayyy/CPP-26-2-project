#include "file/version_store.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <system_error>
#include <utility>

#include "file/document_file.h"
#include "file/sha256.h"
#include "text/utf8.h"

namespace terdoc {
namespace {

constexpr char kIndexHeader[] = "TERDOC VERSIONS 1";
constexpr int kMaxVersion = 9999;  // 파일 이름의 번호는 네 자리

std::filesystem::path PathOf(const std::string& path) {
  return std::filesystem::u8path(path);
}

// "번호\t시각\t글자 수\t해시" 한 줄을 읽음. 형식이 틀리면 false
bool ParseLine(const std::string& line, VersionInfo& info) {
  std::istringstream in(line);
  std::string number;
  std::string chars;
  if (!std::getline(in, number, '\t') || !std::getline(in, info.time, '\t') ||
      !std::getline(in, chars, '\t') || !std::getline(in, info.hash)) {
    return false;
  }
  if (number.empty() || chars.empty() || info.hash.size() != 64) return false;
  for (char ch : number + chars) {
    if (ch < '0' || ch > '9') return false;
  }
  if (number.size() > 4) return false;
  info.number = std::stoi(number);
  info.chars = static_cast<std::size_t>(std::stoull(chars));
  return info.number >= 1;
}

}  // namespace

std::string TextHash(const std::u32string& text) {
  std::string bytes;
  for (CodePoint ch : text) AppendUtf8(ch, bytes);
  return ToHex(Sha256Of(bytes));
}

VersionStore::VersionStore(std::string document_path)
    : folder_(std::move(document_path) + ".versions") {}

std::string VersionStore::IndexPath() const {
  return (PathOf(folder_) / "index.txt").u8string();
}

std::string VersionStore::VersionPath(int number) const {
  char name[16];
  std::snprintf(name, sizeof(name), "v%04d.tdoc", number);
  return (PathOf(folder_) / name).u8string();
}

bool VersionStore::List(std::vector<VersionInfo>& versions,
                        std::string& error) const {
  versions.clear();
  const std::filesystem::path index = PathOf(IndexPath());
  std::error_code ignored;
  if (!std::filesystem::exists(index, ignored)) return true;

  std::ifstream in(index, std::ios::binary);
  std::string line;
  if (!in || !std::getline(in, line) || line != kIndexHeader) {
    error = "버전 목록을 읽을 수 없음: " + IndexPath();
    return false;
  }
  while (std::getline(in, line)) {
    if (line.empty()) continue;
    VersionInfo info;
    // 번호는 1부터 하나씩 늘어야 함. 아니면 목록이 바뀐 것으로 봄
    if (!ParseLine(line, info) ||
        info.number != static_cast<int>(versions.size()) + 1) {
      error = "버전 목록의 " + std::to_string(versions.size() + 2) +
              "번째 줄이 잘못됨: " + IndexPath();
      versions.clear();
      return false;
    }
    versions.push_back(std::move(info));
  }
  return true;
}

bool VersionStore::WriteIndex(const std::vector<VersionInfo>& versions,
                              std::string& error) const {
  std::string bytes = std::string(kIndexHeader) + "\n";
  for (const VersionInfo& info : versions) {
    bytes += std::to_string(info.number) + "\t" + info.time + "\t" +
             std::to_string(info.chars) + "\t" + info.hash + "\n";
  }
  const std::filesystem::path index = PathOf(IndexPath());
  std::filesystem::path temporary = index;
  temporary += ".tmp";
  {
    std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
    out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    out.close();
    if (!out) {
      error = "버전 목록을 쓸 수 없음: " + IndexPath();
      std::error_code ignored;
      std::filesystem::remove(temporary, ignored);
      return false;
    }
  }
  std::error_code code;
  std::filesystem::rename(temporary, index, code);
  if (code) {
    error = "버전 목록 이름을 바꾸지 못함: " + IndexPath();
    std::error_code ignored;
    std::filesystem::remove(temporary, ignored);
    return false;
  }
  return true;
}

VersionResult VersionStore::Save(const std::u32string& text,
                                 const std::string& time, VersionInfo& saved,
                                 std::string& error) {
  std::vector<VersionInfo> versions;
  if (!List(versions, error)) return VersionResult::kError;
  const std::string hash = TextHash(text);
  if (!versions.empty() && versions.back().hash == hash) {
    saved = versions.back();
    return VersionResult::kUnchanged;
  }
  if (static_cast<int>(versions.size()) >= kMaxVersion) {
    error = "버전을 더 남길 수 없음 (최대 " + std::to_string(kMaxVersion) +
            "개)";
    return VersionResult::kError;
  }

  std::error_code code;
  std::filesystem::create_directories(PathOf(folder_), code);
  if (code) {
    error = "버전 폴더를 만들 수 없음: " + folder_;
    return VersionResult::kError;
  }
  VersionInfo info;
  info.number = static_cast<int>(versions.size()) + 1;
  info.time = time;
  info.chars = text.size();
  info.hash = hash;
  // 버전 파일을 먼저 쓰고 목록을 바꿈. 그 사이에 끊기면 목록에 없는 파일만
  // 남고, 다음 저장에서 같은 번호로 덮어씀
  if (!SaveDocument(VersionPath(info.number), text, error)) {
    return VersionResult::kError;
  }
  versions.push_back(info);
  if (!WriteIndex(versions, error)) return VersionResult::kError;
  saved = std::move(info);
  return VersionResult::kOk;
}

VersionResult VersionStore::Load(int number, std::u32string& text,
                                 std::string& error) const {
  std::vector<VersionInfo> versions;
  if (!List(versions, error)) return VersionResult::kError;
  if (number < 1 || number > static_cast<int>(versions.size())) {
    error = std::to_string(number) + "번 버전이 없음";
    return VersionResult::kNotFound;
  }
  const VersionInfo& info = versions[static_cast<std::size_t>(number - 1)];
  std::u32string loaded;
  switch (LoadDocument(VersionPath(number), loaded)) {
    case LoadResult::kOk:
      break;
    case LoadResult::kNotFound:
      error = std::to_string(number) + "번 버전 파일이 없음: " +
              VersionPath(number);
      return VersionResult::kDamaged;
    case LoadResult::kNotDocument:
    case LoadResult::kReadError:
      error = std::to_string(number) + "번 버전 파일을 읽을 수 없음: " +
              VersionPath(number);
      return VersionResult::kDamaged;
  }
  if (TextHash(loaded) != info.hash) {
    error = std::to_string(number) +
            "번 버전의 해시가 목록과 다름 (파일이 바뀌었거나 깨짐)";
    return VersionResult::kDamaged;
  }
  text = std::move(loaded);
  return VersionResult::kOk;
}

}  // namespace terdoc
