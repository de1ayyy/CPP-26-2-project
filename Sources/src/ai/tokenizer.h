// 검색과 분류에 쓰는 낱말(토큰) 나누기.
// 수업(14-1)의 문서 검색은 공백으로 단어를 나누는데, 한글은 조사가 붙어
// "디스크가"와 "디스크를"이 서로 다른 단어가 됨. 형태소 분석기 없이 이를 맞추려고
// 한글은 음절 2개씩 묶은 2-gram으로, 영문과 숫자는 소문자 단어로 나눔.

#ifndef TERDOC_AI_TOKENIZER_H_
#define TERDOC_AI_TOKENIZER_H_

#include <functional>
#include <string>
#include <vector>

namespace terdoc {

// 글을 토큰으로 나눔.
//   "디스크가 가득 참" → 디스, 스크, 크가, 가득, 참
//   "Disk /var 98%"   → disk, var, 98
// with_unigrams가 true면 한글 음절 하나짜리 토큰도 함께 넣음 (분류 특징용).
std::vector<std::string> Tokenize(const std::string& text,
                                  bool with_unigrams = false);

// Tokenize와 같은 토큰을 같은 순서로 하나씩 visit에 넘김. 토큰 배열을 만들지
// 않으므로 큰 문서(1MB면 토큰 약 100만 개)를 분류할 때 메모리를 덜 씀
void ForEachToken(const std::string& text, bool with_unigrams,
                  const std::function<void(const std::string&)>& visit);
// 편집기 버퍼처럼 이미 글자 배열인 글. UTF-8로 바꿨다 되돌리지 않음
void ForEachToken(const std::u32string& text, bool with_unigrams,
                  const std::function<void(const std::string&)>& visit);

// 수업(14-1) 방식: 문장 부호를 지우고 소문자로 바꾼 뒤 공백으로 나눔.
//   "디스크가 가득 참." → 디스크가, 가득, 참
// 음절 2-gram과 검색 정확도를 비교하는 데 씀.
std::vector<std::string> TokenizeWords(const std::string& text);

// 한글 음절의 초성만 남긴 글. 한글이 아닌 글자는 그대로 둠.
//   "디스크 용량" → "ㄷㅅㅋ ㅇㄹ"
std::string Choseong(const std::string& text);

// 초성(ㄱ~ㅎ)과 공백으로만 된 글이고 초성이 2개 이상이면 true
bool IsChoseongQuery(const std::string& text);

}  // namespace terdoc

#endif  // TERDOC_AI_TOKENIZER_H_
