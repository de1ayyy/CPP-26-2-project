// UTF-8 문자열과 유니코드 코드 포인트를 서로 바꾸고, 글자가 터미널에서
// 차지하는 칸 수(한글은 2칸, 영문은 1칸)를 계산함.

#ifndef TERDOC_TEXT_UTF8_H_
#define TERDOC_TEXT_UTF8_H_

#include <string>
#include <vector>

namespace terdoc {

// 유니코드 코드 포인트 하나. char32_t는 32비트 문자 자료형임.
using CodePoint = char32_t;

// 잘못된 UTF-8 바이트를 만났을 때 대신 넣는 문자 (U+FFFD)
constexpr CodePoint kReplacementChar = 0xFFFD;

// 바이트를 하나씩 받아 글자로 바꿈. 키보드 입력처럼 바이트가 나뉘어 들어올 때 씀.
class Utf8Decoder {
 public:
  // 바이트 하나를 넣고, 완성된 글자가 있으면 out 뒤에 붙임.
  // 잘못된 바이트는 U+FFFD로 바꿔서 붙임.
  void Feed(unsigned char byte, std::vector<CodePoint>& out);

  // 아직 끝나지 않은 글자가 남아 있으면 true
  bool HasPending() const { return remaining_ > 0; }

 private:
  void Start(CodePoint bits, int continuation_bytes);
  CodePoint Finish() const;

  CodePoint value_ = 0;  // 지금까지 모은 비트
  int remaining_ = 0;    // 더 받아야 하는 이어지는 바이트 수
  int length_ = 0;       // 이 글자의 전체 바이트 수
};

// UTF-8 문자열 전체를 코드 포인트 배열로 바꿈.
std::vector<CodePoint> DecodeUtf8(const std::string& text);

// text의 offset 바이트부터 끝까지를 바로 u32string으로 바꿈. 큰 문서를 열 때
// 중간 배열과 부분 문자열을 만들지 않아 메모리를 덜 씀
std::u32string DecodeUtf8Text(const std::string& text, std::size_t offset = 0);

// 코드 포인트 하나를 UTF-8 바이트로 바꿔 out 뒤에 붙임.
void AppendUtf8(CodePoint code_point, std::string& out);

// 코드 포인트 배열을 UTF-8 문자열로 바꿈.
std::string EncodeUtf8(const std::vector<CodePoint>& code_points);

// 터미널에서 차지하는 칸 수. 한글·한자 같은 넓은 글자는 2,
// 앞 글자에 붙는 결합 문자와 제어 문자는 0, 나머지는 1.
int DisplayWidth(CodePoint code_point);

// 문자열 전체가 차지하는 칸 수 (같은 이름의 함수 중복 정의)
int DisplayWidth(const std::string& text);

}  // namespace terdoc

#endif  // TERDOC_TEXT_UTF8_H_
