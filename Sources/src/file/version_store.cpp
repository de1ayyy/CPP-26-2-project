#include "file/version_store.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <ostream>
#include <sstream>
#include <system_error>
#include <utility>

#include "file/command_record.h"
#include "file/document_file.h"
#include "file/sha256.h"
#include "text/utf8.h"

namespace terdoc {
namespace {

// 2판부터 줄 끝에 해시 체인 값을 붙임. 1판(34번) 목록도 읽으며, 그때는
// 체인 값을 읽으면서 구하고 다음 저장에서 2판으로 바꿔 씀
constexpr char kIndexHeader[] = "TERDOC VERSIONS 2";
constexpr char kIndexHeaderV1[] = "TERDOC VERSIONS 1";
constexpr int kMaxVersion = 9999;  // 파일 이름의 번호는 네 자리
constexpr std::size_t kHexLength = 64;

std::filesystem::path PathOf(const std::string& path) {
  return std::filesystem::u8path(path);
}

// "번호\t시각\t글자 수\t해시[\t체인]" 한 줄을 읽음. with_chain이면 체인
// 칸이 있어야 함. 형식이 틀리면 false
bool ParseLine(const std::string& line, bool with_chain, VersionInfo& info) {
  std::istringstream in(line);
  std::string number;
  std::string chars;
  if (!std::getline(in, number, '\t') || !std::getline(in, info.time, '\t') ||
      !std::getline(in, chars, '\t')) {
    return false;
  }
  if (with_chain) {
    if (!std::getline(in, info.hash, '\t') || !std::getline(in, info.chain) ||
        info.chain.size() != kHexLength) {
      return false;
    }
  } else if (!std::getline(in, info.hash)) {
    return false;
  }
  if (number.empty() || chars.empty() || info.hash.size() != kHexLength) {
    return false;
  }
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

std::string ChainHash(const std::string& previous, const VersionInfo& info) {
  const std::string start =
      previous.empty() ? std::string(kHexLength, '0') : previous;
  return ToHex(Sha256Of(start + "\t" + std::to_string(info.number) + "\t" +
                        info.time + "\t" + std::to_string(info.chars) +
                        "\t" + info.hash));
}

int FirstChainBreak(const std::vector<VersionInfo>& versions) {
  // 앞 줄은 목록에 적힌 체인 값을 씀. 그래야 고친 줄 하나만 맞지 않고 뒤의
  // 줄은 맞아, 바뀐 위치를 정확히 알 수 있음
  std::string previous;
  for (const VersionInfo& info : versions) {
    if (ChainHash(previous, info) != info.chain) return info.number;
    previous = info.chain;
  }
  return 0;
}

const char* StateName(VersionState state) {
  switch (state) {
    case VersionState::kOk:
      return "맞음";
    case VersionState::kIndexChanged:
      return "목록이 바뀜";
    case VersionState::kFileChanged:
      return "파일이 바뀜";
    case VersionState::kFileMissing:
      return "파일 없음";
  }
  return "";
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
  if (!in || !std::getline(in, line) ||
      (line != kIndexHeader && line != kIndexHeaderV1)) {
    error = "버전 목록을 읽을 수 없음: " + IndexPath();
    return false;
  }
  const bool with_chain = line == kIndexHeader;
  while (std::getline(in, line)) {
    if (line.empty()) continue;
    VersionInfo info;
    // 번호는 1부터 하나씩 늘어야 함. 아니면 목록이 바뀐 것으로 봄
    if (!ParseLine(line, with_chain, info) ||
        info.number != static_cast<int>(versions.size()) + 1) {
      error = "버전 목록의 " + std::to_string(versions.size() + 2) +
              "번째 줄이 잘못됨: " + IndexPath();
      versions.clear();
      return false;
    }
    if (!with_chain) {
      info.chain = ChainHash(versions.empty() ? "" : versions.back().chain,
                             info);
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
             std::to_string(info.chars) + "\t" + info.hash + "\t" +
             info.chain + "\n";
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
  // 체인이 끊긴 목록 위에 새 버전을 이어 붙이지 않음 (바뀐 흔적을 덮지 않음)
  const int broken = FirstChainBreak(versions);
  if (broken != 0) {
    error = "버전 목록의 " + std::to_string(broken) +
            "번 버전 줄이 바뀜 (해시 체인이 맞지 않음). terdoc --verify로 확인";
    return VersionResult::kError;
  }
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
  info.chain = ChainHash(versions.empty() ? "" : versions.back().chain, info);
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
  // 이 버전까지의 목록 줄이 바뀌지 않았는지 체인으로 확인함
  const std::vector<VersionInfo> upto(versions.begin(),
                                      versions.begin() + number);
  const int broken = FirstChainBreak(upto);
  if (broken != 0) {
    error = std::to_string(broken) +
            "번 버전의 목록 줄이 바뀜 (해시 체인이 맞지 않음)";
    return VersionResult::kDamaged;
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

bool VersionStore::Verify(VerifyReport& report, std::string& error) const {
  report = VerifyReport();
  std::vector<VersionInfo> versions;
  if (!List(versions, error)) return false;
  std::string previous;
  for (const VersionInfo& info : versions) {
    VersionCheck check;
    check.number = info.number;
    std::u32string loaded;
    if (ChainHash(previous, info) != info.chain) {
      check.state = VersionState::kIndexChanged;
    } else if (LoadDocument(VersionPath(info.number), loaded) !=
               LoadResult::kOk) {
      check.state = VersionState::kFileMissing;
    } else if (TextHash(loaded) != info.hash) {
      check.state = VersionState::kFileChanged;
    }
    if (check.state != VersionState::kOk && report.first_broken == 0) {
      report.first_broken = info.number;
    }
    report.checks.push_back(check);
    previous = info.chain;
  }
  return true;
}

namespace {

// 문서 안의 명령·로그 기록을 검사해 결과를 적음. 바뀐 기록이 없으면 true
bool VerifyRecords(const std::string& path, std::ostream& out) {
  std::u32string text;
  if (LoadDocument(path, text) != LoadResult::kOk) return true;
  std::string utf8;
  for (CodePoint ch : text) AppendUtf8(ch, utf8);
  const std::vector<RecordCheck> checks = CheckRecords(utf8);
  if (checks.empty()) return true;
  std::size_t broken = 0;
  for (const RecordCheck& check : checks) {
    if (check.ok) continue;
    ++broken;
    out << check.line << "번째 줄 기록이 바뀜: " << check.header << "\n";
  }
  if (broken == 0) {
    out << "명령·로그 기록 " << checks.size() << "개 모두 맞음\n";
    return true;
  }
  out << "명령·로그 기록 " << checks.size() << "개 중 " << broken
      << "개가 바뀜\n";
  return false;
}

}  // namespace

int RunVerifyCommand(const std::vector<std::string>& args, std::ostream& out,
                     std::ostream& err) {
  if (args.size() != 1) {
    err << "사용법: terdoc --verify <문서.tdoc>\n";
    return 1;
  }
  const VersionStore store(args[0]);
  std::vector<VersionInfo> versions;
  VerifyReport report;
  std::string error;
  if (!store.List(versions, error) || !store.Verify(report, error)) {
    err << error << "\n";
    return 1;
  }
  bool ok = true;
  if (versions.empty()) {
    out << "남긴 버전이 없음: " << store.folder() << "\n";
  } else {
    for (std::size_t i = 0; i < versions.size(); ++i) {
      const VersionInfo& info = versions[i];
      out << info.number << "번  " << info.time << "  " << info.chars
          << "자  " << info.hash.substr(0, 8) << "  "
          << StateName(report.checks[i].state) << "\n";
    }
    if (report.ok()) {
      out << "버전 " << versions.size() << "개 모두 맞음 (마지막 체인 "
          << versions.back().chain.substr(0, 16) << ")\n";
    } else {
      out << report.first_broken << "번 버전부터 맞지 않음\n";
      ok = false;
    }
  }
  if (!VerifyRecords(args[0], out)) ok = false;
  return ok ? 0 : 1;
}

}  // namespace terdoc
