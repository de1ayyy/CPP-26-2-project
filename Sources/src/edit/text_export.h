// 문서를 다른 사람에게 보낼 파일로 내보냄 (TXT, HTML).
// 본문에 표시 글자로 저장한 서식(**굵게**, __밑줄__, ->정렬<-, 쪽 나눔 줄)을
// TXT에서는 빼고, HTML에서는 <b>, <u>, 정렬, 쪽 나누기로 바꿈.
// TXT는 원본과 줄 수가 같아, 원본의 줄 번호로 내보낸 글을 찾을 수 있음.
// HTML에는 본문 SHA-256과 같은 본문의 버전을 적어, --verify의 목록과 맞춰
// 어느 버전을 내보냈는지 확인할 수 있음.

#ifndef TERDOC_EDIT_TEXT_EXPORT_H_
#define TERDOC_EDIT_TEXT_EXPORT_H_

#include <iosfwd>
#include <string>
#include <vector>

namespace terdoc {

enum class ExportFormat { kText, kHtml };

// 출력 파일 이름의 확장자(.txt, .html, .htm, 대소문자 무관)로 형식을 고름.
// 모르는 확장자면 false
bool ExportFormatOf(const std::string& path, ExportFormat& format);

// 표시 글자를 뺀 글 (UTF-8). 쪽 나눔 줄은 빈 줄로 바꿈.
// 줄바꿈을 뺀 글자 수는 CountChars(text).with_spaces와 같음
std::string ExportText(const std::u32string& text);

// HTML 아래쪽에 적는 원본 정보
struct ExportSource {
  std::string file;     // 원본 문서 이름
  std::string hash;     // 본문 SHA-256 (16진수). 비었으면 적지 않음
  std::string version;  // 같은 본문의 버전 설명 (예: "3번 버전(…)과 같음")
};

// 문서 제목: "제목:"으로 시작하는 첫 줄의 나머지(표시 글자 뺌). 없으면 빈 글
std::string DocumentTitle(const std::u32string& text);

// 한 파일로 된 HTML 문서 (UTF-8). 쪽마다 <section>, 줄마다 <div>를 쓰고,
// 인쇄하면 쪽 나눔 자리에서 쪽이 나뉨. title이 비었으면 source.file을 씀
std::string ExportHtml(const std::u32string& text, const std::string& title,
                       const ExportSource& source);

// terdoc --export <문서.tdoc> <출력 파일.txt|.html>
// 성공하면 0, 문서를 읽거나 파일을 쓸 수 없으면 1
int RunExportCommand(const std::vector<std::string>& args, std::ostream& out,
                     std::ostream& err);

}  // namespace terdoc

#endif  // TERDOC_EDIT_TEXT_EXPORT_H_
