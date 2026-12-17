#include "edit/text_export.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <ostream>
#include <system_error>

#include "edit/text_format.h"
#include "file/document_file.h"
#include "file/version_store.h"
#include "text/utf8.h"

namespace terdoc {
namespace {

// 줄 하나의 범위 [begin, end). end는 줄바꿈 자리이거나 글 끝
struct Line {
  std::size_t begin = 0;
  std::size_t end = 0;
};

// 줄바꿈으로 나눈 줄들. 줄 수는 줄바꿈 수 + 1
std::vector<Line> Lines(const std::u32string& text) {
  std::vector<Line> lines;
  std::size_t begin = 0;
  while (true) {
    const std::size_t end = text.find(U'\n', begin);
    if (end == std::u32string::npos) {
      lines.push_back({begin, text.size()});
      return lines;
    }
    lines.push_back({begin, end});
    begin = end + 1;
  }
}

// HTML 본문에 글자 하나를 넣음. 특수 문자는 바꾸고, 탭을 뺀 제어 문자는 뺌
void AppendEscaped(char32_t ch, std::string& html) {
  switch (ch) {
    case U'&': html += "&amp;"; return;
    case U'<': html += "&lt;"; return;
    case U'>': html += "&gt;"; return;
    case U'"': html += "&quot;"; return;
    default: break;
  }
  if (ch < 0x20 && ch != U'\t') return;
  AppendUtf8(ch, html);
}

void AppendEscaped(const std::string& utf8, std::string& html) {
  for (CodePoint ch : DecodeUtf8(utf8)) AppendEscaped(ch, html);
}

// 서식이 바뀔 때 닫고 여는 태그. 늘 <b><u> 순서로 열고 거꾸로 닫아 짝이 맞음
void OpenTags(std::uint8_t style, std::string& html) {
  if (style & kStyleBold) html += "<b>";
  if (style & kStyleUnderline) html += "<u>";
}

void CloseTags(std::uint8_t style, std::string& html) {
  if (style & kStyleUnderline) html += "</u>";
  if (style & kStyleBold) html += "</b>";
}

constexpr char kHtmlStyle[] =
    "body { max-width: 52em; margin: 2em auto; padding: 0 1em;"
    " font-family: monospace; line-height: 1.6; }\n"
    // 한글은 낱말 가운데서 줄을 바꾸지 않고, 긴 경로처럼 빈칸 없는 글만 자름
    ".page div { white-space: pre-wrap; word-break: keep-all;"
    " overflow-wrap: anywhere; }\n"
    ".page + .page { border-top: 1px dashed #999; margin-top: 2em;"
    " padding-top: 2em; }\n"
    ".center { text-align: center; }\n"
    ".right { text-align: right; }\n"
    "footer { margin-top: 3em; padding-top: 0.5em; border-top: 1px solid #ccc;"
    " color: #666; font-size: 0.85em; overflow-wrap: anywhere; }\n"
    "@media print {\n"
    "  body { margin: 0; max-width: none; }\n"
    "  .page + .page { break-before: page; border-top: none; margin-top: 0;"
    " padding-top: 0; }\n"
    "}\n";

// 문서와 같은 본문의 버전을 찾아 설명함. 같은 버전이 있으면 해시 체인도 검사함
std::string VersionNote(const std::string& document, const std::string& hash) {
  const VersionStore store(document);
  std::vector<VersionInfo> versions;
  std::string error;
  if (!store.List(versions, error)) return "버전 목록을 읽을 수 없음";
  if (versions.empty()) return "남긴 버전 없음";
  for (auto it = versions.rbegin(); it != versions.rend(); ++it) {
    if (it->hash != hash) continue;
    std::string note = std::to_string(it->number) + "번 버전(" + it->time +
                       ")과 같음";
    VerifyReport report;
    if (!store.Verify(report, error)) return note + ", 버전 검사를 못 함";
    if (report.ok()) return note + ", 해시 체인 맞음";
    return note + ", 해시 체인이 " + std::to_string(report.first_broken) +
           "번부터 맞지 않음";
  }
  return "남긴 버전과 다름 (마지막 " + std::to_string(versions.back().number) +
         "번)";
}

std::filesystem::path PathOf(const std::string& path) {
  return std::filesystem::u8path(path);
}

}  // namespace

bool ExportFormatOf(const std::string& path, ExportFormat& format) {
  std::string extension = PathOf(path).extension().u8string();
  for (char& c : extension) {
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
  }
  if (extension == ".txt") {
    format = ExportFormat::kText;
    return true;
  }
  if (extension == ".html" || extension == ".htm") {
    format = ExportFormat::kHtml;
    return true;
  }
  return false;
}

std::string ExportText(const std::u32string& text) {
  const std::vector<std::uint8_t> styles = StyleMap(text);
  const std::vector<Line> lines = Lines(text);
  std::string out;
  for (std::size_t n = 0; n < lines.size(); ++n) {
    if (n > 0) out += '\n';
    const Line& line = lines[n];
    if (IsPageBreak(text, line.begin, line.end)) continue;  // 빈 줄로 남김
    for (std::size_t i = line.begin; i < line.end; ++i) {
      if ((styles[i] & kStyleMark) == 0) AppendUtf8(text[i], out);
    }
  }
  return out;
}

std::string DocumentTitle(const std::u32string& text) {
  static const std::u32string kTitle = U"제목:";
  const std::vector<std::uint8_t> styles = StyleMap(text);
  for (const Line& line : Lines(text)) {
    std::u32string content;
    for (std::size_t i = line.begin; i < line.end; ++i) {
      if ((styles[i] & kStyleMark) == 0) content += text[i];
    }
    if (content.compare(0, kTitle.size(), kTitle) != 0) continue;
    std::size_t begin = kTitle.size();
    std::size_t end = content.size();
    while (begin < end && (content[begin] == U' ' || content[begin] == U'\t')) {
      ++begin;
    }
    while (end > begin && (content[end - 1] == U' ' ||
                           content[end - 1] == U'\t')) {
      --end;
    }
    std::string title;
    for (std::size_t i = begin; i < end; ++i) AppendUtf8(content[i], title);
    return title;
  }
  return "";
}

std::string ExportHtml(const std::u32string& text, const std::string& title,
                       const ExportSource& source) {
  const std::vector<std::uint8_t> styles = StyleMap(text);
  std::string html =
      "<!DOCTYPE html>\n<html lang=\"ko\">\n<head>\n<meta charset=\"utf-8\">\n"
      "<meta name=\"generator\" content=\"terdoc\">\n";
  if (!source.hash.empty()) {
    html += "<meta name=\"terdoc-sha256\" content=\"" + source.hash + "\">\n";
  }
  html += "<title>";
  AppendEscaped(title.empty() ? source.file : title, html);
  html += "</title>\n<style>\n";
  html += kHtmlStyle;
  html += "</style>\n</head>\n<body>\n<main>\n<section class=\"page\">\n";

  for (const Line& line : Lines(text)) {
    if (IsPageBreak(text, line.begin, line.end)) {
      html += "</section>\n<section class=\"page\">\n";
      continue;
    }
    const LineAlign align = AlignOf(text, line.begin, line.end);
    if (align.align == Align::kCenter) {
      html += "<div class=\"center\">";
    } else if (align.align == Align::kRight) {
      html += "<div class=\"right\">";
    } else {
      html += "<div>";
    }
    const std::size_t before = html.size();
    std::uint8_t current = kStylePlain;
    for (std::size_t i = line.begin; i < line.end; ++i) {
      if (styles[i] & kStyleMark) continue;
      const std::uint8_t style = styles[i] & (kStyleBold | kStyleUnderline);
      if (style != current) {
        CloseTags(current, html);
        OpenTags(style, html);
        current = style;
      }
      AppendEscaped(text[i], html);
    }
    CloseTags(current, html);
    if (html.size() == before) html += "<br>";  // 빈 줄도 높이를 가짐
    html += "</div>\n";
  }

  html += "</section>\n</main>\n<footer>터독터독에서 내보냄";
  if (!source.file.empty()) {
    html += " · 원본 <code>";
    AppendEscaped(source.file, html);
    html += "</code>";
  }
  if (!source.hash.empty()) {
    html += "<br>본문 SHA-256 <code>" + source.hash + "</code>";
  }
  if (!source.version.empty()) {
    html += "<br>";
    AppendEscaped(source.version, html);
  }
  html += "</footer>\n</body>\n</html>\n";
  return html;
}

int RunExportCommand(const std::vector<std::string>& args, std::ostream& out,
                     std::ostream& err) {
  if (args.size() != 2) {
    err << "사용법: terdoc --export <문서.tdoc> <출력 파일.txt|.html>\n";
    return 1;
  }
  const std::string& document = args[0];
  const std::string& output = args[1];
  ExportFormat format = ExportFormat::kText;
  if (!ExportFormatOf(output, format)) {
    err << "출력 파일 이름은 .txt나 .html로 끝나야 함: " << output << "\n";
    return 1;
  }
  std::u32string text;
  switch (LoadDocument(document, text)) {
    case LoadResult::kOk:
      break;
    case LoadResult::kNotFound:
      err << "문서가 없음: " << document << "\n";
      return 1;
    case LoadResult::kNotDocument:
      err << "터독터독 문서가 아님: " << document << "\n";
      return 1;
    case LoadResult::kReadError:
      err << "문서를 읽을 수 없음: " << document << "\n";
      return 1;
  }
  std::error_code code;
  if (std::filesystem::equivalent(PathOf(document), PathOf(output), code)) {
    err << "원본 문서와 출력 파일이 같음: " << output << "\n";
    return 1;
  }

  std::string bytes;
  ExportSource source;
  if (format == ExportFormat::kText) {
    bytes = ExportText(text);
  } else {
    source.file = PathOf(document).filename().u8string();
    source.hash = TextHash(text);
    source.version = VersionNote(document, source.hash);
    bytes = ExportHtml(text, DocumentTitle(text), source);
  }

  std::ofstream file(PathOf(output), std::ios::binary | std::ios::trunc);
  if (file) {
    file.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
  }
  file.close();
  if (!file) {
    err << "파일을 쓸 수 없음: " << output << "\n";
    return 1;
  }

  const CharCount count = CountChars(text);
  out << (format == ExportFormat::kText ? "TXT" : "HTML") << "로 내보냄: "
      << output << " (" << count.with_spaces << "자, 쪽 "
      << PageStarts(text).size() << "개";
  if (format == ExportFormat::kHtml) {
    out << ", 본문 SHA-256 " << source.hash.substr(0, 12) << ", "
        << source.version;
  }
  out << ")\n";
  return 0;
}

}  // namespace terdoc
