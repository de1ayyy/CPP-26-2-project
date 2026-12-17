// TXT·HTML 내보내기를 확인함.

#include <cstddef>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <random>
#include <sstream>
#include <string>
#include <vector>

#include "edit/text_export.h"
#include "edit/text_format.h"
#include "file/document_file.h"
#include "file/version_store.h"
#include "test_runner.h"
#include "text/utf8.h"

namespace {

std::size_t Count(const std::string& text, const std::string& part) {
  std::size_t count = 0;
  for (std::size_t at = text.find(part); at != std::string::npos;
       at = text.find(part, at + part.size())) {
    ++count;
  }
  return count;
}

std::string ReadFile(const std::filesystem::path& path) {
  std::ifstream in(path, std::ios::binary);
  return std::string((std::istreambuf_iterator<char>(in)),
                     std::istreambuf_iterator<char>());
}

// 시험마다 비우고 쓰는 임시 폴더. 끝나면 지움
class TempFolder {
 public:
  TempFolder()
      : path_(std::filesystem::temp_directory_path() / "terdoc_export_test") {
    std::filesystem::remove_all(path_);
    std::filesystem::create_directories(path_);
  }
  ~TempFolder() {
    std::error_code ignored;
    std::filesystem::remove_all(path_, ignored);
  }
  std::string File(const std::string& name) const {
    return (path_ / name).u8string();
  }

 private:
  std::filesystem::path path_;
};

}  // namespace

TEST(TextExport, ChoosesFormatByExtension) {
  terdoc::ExportFormat format = terdoc::ExportFormat::kText;
  EXPECT_TRUE(terdoc::ExportFormatOf("보고서.HTML", format));
  EXPECT_TRUE(format == terdoc::ExportFormat::kHtml);
  EXPECT_TRUE(terdoc::ExportFormatOf("a/b.htm", format));
  EXPECT_TRUE(format == terdoc::ExportFormat::kHtml);
  EXPECT_TRUE(terdoc::ExportFormatOf("보고서.txt", format));
  EXPECT_TRUE(format == terdoc::ExportFormat::kText);
  EXPECT_FALSE(terdoc::ExportFormatOf("보고서.tdoc", format));
  EXPECT_FALSE(terdoc::ExportFormatOf("보고서", format));
}

TEST(TextExport, TextDropsMarksAndKeepsLines) {
  const std::u32string text =
      U"**굵게** 와 __밑줄__\n->가운데<-\n--- 쪽 나눔 ---\n->오른쪽->\n";
  EXPECT_EQ(terdoc::ExportText(text),
            std::string("굵게 와 밑줄\n가운데\n\n오른쪽\n"));
  // 짝이 없는 표시는 보통 글자로 남음
  EXPECT_EQ(terdoc::ExportText(U"a ** b\n__"), std::string("a ** b\n__"));
}

TEST(TextExport, TextHasSameCharsAndLinesAsCount) {
  // 표시, 쪽 나눔, 보통 글자를 무작위로 이어 붙인 문서 300개
  const std::vector<std::u32string> pieces = {
      U"**", U"__", U"->", U"<-", U"\n", U"--- 쪽 나눔 ---", U"가",
      U"a",  U" ",  U"*",  U"_",  U"-",  U"<",               U"\t"};
  std::mt19937 random(2026);
  for (int round = 0; round < 300; ++round) {
    std::u32string text;
    const int length = static_cast<int>(random() % 40);
    for (int i = 0; i < length; ++i) text += pieces[random() % pieces.size()];
    const std::vector<terdoc::CodePoint> out =
        terdoc::DecodeUtf8(terdoc::ExportText(text));
    std::size_t chars = 0;
    std::size_t lines = 0;
    for (terdoc::CodePoint ch : out) (ch == U'\n' ? lines : chars) += 1;
    EXPECT_EQ(chars, terdoc::CountChars(text).with_spaces);
    std::size_t original_lines = 0;
    for (char32_t ch : text) original_lines += ch == U'\n';
    EXPECT_EQ(lines, original_lines);
    // HTML의 태그도 늘 짝이 맞음
    const std::string html = terdoc::ExportHtml(text, "t", {});
    EXPECT_EQ(Count(html, "<b>"), Count(html, "</b>"));
    EXPECT_EQ(Count(html, "<u>"), Count(html, "</u>"));
    EXPECT_EQ(Count(html, "<section"), terdoc::PageStarts(text).size());
  }
}

TEST(TextExport, HtmlTurnsMarksIntoTags) {
  const std::string html = terdoc::ExportHtml(
      U"**굵__게__**와 __밑줄__\n\n->가운데<-\n->오른쪽->", "제목", {});
  EXPECT_TRUE(html.find("<div><b>굵</b><b><u>게</u></b>와 <u>밑줄</u></div>") !=
              std::string::npos);
  EXPECT_TRUE(html.find("<div><br></div>") != std::string::npos);
  EXPECT_TRUE(html.find("<div class=\"center\">가운데</div>") !=
              std::string::npos);
  EXPECT_TRUE(html.find("<div class=\"right\">오른쪽</div>") !=
              std::string::npos);
  EXPECT_EQ(Count(html, "**"), std::size_t(0));
}

TEST(TextExport, HtmlEscapesTextAndSplitsPages) {
  const std::string html = terdoc::ExportHtml(
      U"<script>&\"\n--- 쪽 나눔 ---\n둘째 쪽", "a<b", {"r.tdoc", "ab12", ""});
  EXPECT_TRUE(html.find("<div>&lt;script&gt;&amp;&quot;</div>") !=
              std::string::npos);
  EXPECT_EQ(Count(html, "<script>"), std::size_t(0));
  EXPECT_TRUE(html.find("<title>a&lt;b</title>") != std::string::npos);
  EXPECT_EQ(Count(html, "<section class=\"page\">"), std::size_t(2));
  EXPECT_TRUE(html.find("break-before: page") != std::string::npos);
  EXPECT_TRUE(html.find("<meta name=\"terdoc-sha256\" content=\"ab12\">") !=
              std::string::npos);
  EXPECT_EQ(Count(html, "쪽 나눔"), std::size_t(0));
}

TEST(TextExport, FindsTitleLine) {
  EXPECT_EQ(terdoc::DocumentTitle(U"\n제목:  **디스크** 가득 참 \n제목: 둘"),
            std::string("디스크 가득 참"));
  EXPECT_EQ(terdoc::DocumentTitle(U"제목 없음"), std::string(""));
}

TEST(TextExport, CommandWritesFilesAndNamesVersion) {
  const TempFolder folder;
  const std::string document = folder.File("보고서.tdoc");
  const std::u32string text = U"제목: 디스크\n**원인** 로그\n";
  std::string error;
  EXPECT_TRUE(terdoc::SaveDocument(document, text, error));

  std::ostringstream out;
  std::ostringstream err;
  EXPECT_EQ(terdoc::RunExportCommand({document, folder.File("보고서.txt")},
                                     out, err),
            0);
  EXPECT_EQ(ReadFile(std::filesystem::u8path(folder.File("보고서.txt"))),
            std::string("제목: 디스크\n원인 로그\n"));

  // 버전이 없을 때와, 같은 본문을 버전으로 남긴 뒤
  const std::string html_path = folder.File("보고서.html");
  EXPECT_EQ(terdoc::RunExportCommand({document, html_path}, out, err), 0);
  std::string html = ReadFile(std::filesystem::u8path(html_path));
  EXPECT_TRUE(html.find("남긴 버전 없음") != std::string::npos);
  EXPECT_TRUE(html.find(terdoc::TextHash(text)) != std::string::npos);
  EXPECT_TRUE(html.find("<title>디스크</title>") != std::string::npos);

  terdoc::VersionStore store(document);
  terdoc::VersionInfo saved;
  EXPECT_TRUE(store.Save(text, "2026-12-17 21:00", saved, error) ==
              terdoc::VersionResult::kOk);
  EXPECT_EQ(terdoc::RunExportCommand({document, html_path}, out, err), 0);
  html = ReadFile(std::filesystem::u8path(html_path));
  EXPECT_TRUE(html.find("1번 버전(2026-12-17 21:00)과 같음, 해시 체인 맞음") !=
              std::string::npos);
  EXPECT_EQ(err.str(), std::string(""));
}

TEST(TextExport, CommandRejectsBadArguments) {
  const TempFolder folder;
  std::ostringstream out;
  std::ostringstream err;
  EXPECT_EQ(terdoc::RunExportCommand({}, out, err), 1);
  EXPECT_EQ(terdoc::RunExportCommand({folder.File("없음.tdoc"),
                                      folder.File("a.txt")},
                                     out, err),
            1);
  EXPECT_EQ(terdoc::RunExportCommand({folder.File("a.tdoc"),
                                      folder.File("a.pdf")},
                                     out, err),
            1);
  // 원본을 덮어쓰지 않음
  const std::string document = folder.File("a.txt");
  std::string error;
  EXPECT_TRUE(terdoc::SaveDocument(document, U"본문", error));
  EXPECT_EQ(terdoc::RunExportCommand({document, document}, out, err), 1);
  std::u32string text;
  EXPECT_TRUE(terdoc::LoadDocument(document, text) == terdoc::LoadResult::kOk);
  EXPECT_TRUE(text == U"본문");
}
