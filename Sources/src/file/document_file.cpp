#include "file/document_file.h"

#include <filesystem>
#include <fstream>
#include <iterator>
#include <system_error>
#include <vector>

#include "text/utf8.h"

namespace terdoc {
namespace {

constexpr char kHeader[] = "TERDOC 1\n";

// UTF-8 경로를 운영체제에 맞는 경로로 바꿈 (Windows에서 한글 파일 이름을 쓰기 위함)
std::filesystem::path PathOf(const std::string& path) {
  return std::filesystem::u8path(path);
}

}  // namespace

LoadResult LoadDocument(const std::string& path, std::u32string& text) {
  const std::filesystem::path file = PathOf(path);
  std::error_code ignored;
  if (!std::filesystem::exists(file, ignored)) return LoadResult::kNotFound;

  std::ifstream in(file, std::ios::binary);
  if (!in) return LoadResult::kReadError;
  const std::string bytes((std::istreambuf_iterator<char>(in)),
                          std::istreambuf_iterator<char>());
  if (in.bad()) return LoadResult::kReadError;

  const std::string header = kHeader;
  if (bytes.compare(0, header.size(), header) != 0) {
    return LoadResult::kNotDocument;
  }
  const std::vector<CodePoint> body = DecodeUtf8(bytes.substr(header.size()));
  text.assign(body.begin(), body.end());
  return LoadResult::kOk;
}

bool SaveDocument(const std::string& path, const std::u32string& text,
                  std::string& error) {
  const std::filesystem::path file = PathOf(path);
  std::filesystem::path temporary = file;
  temporary += ".tmp";

  std::string bytes = kHeader;
  for (CodePoint ch : text) AppendUtf8(ch, bytes);

  {
    std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
    if (!out) {
      error = "저장할 수 없는 경로임: " + path;
      return false;
    }
    out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    out.close();
    if (!out) {
      error = "파일을 쓰는 중 오류가 남: " + path;
      std::error_code ignored;
      std::filesystem::remove(temporary, ignored);
      return false;
    }
  }

  std::error_code code;
  std::filesystem::rename(temporary, file, code);
  if (code) {
    error = "파일 이름을 바꾸지 못함: " + path;
    std::error_code ignored;
    std::filesystem::remove(temporary, ignored);
    return false;
  }
  return true;
}

}  // namespace terdoc
