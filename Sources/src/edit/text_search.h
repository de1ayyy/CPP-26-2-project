// 문서 안에서 글 찾기.
// 문서 글(UTF-32)과 찾을 글을 받아 커서 다음이나 앞에서 찾은 위치를 돌려줌.
// 끝까지 찾지 못하면 반대쪽 끝에서 다시 찾음(한 바퀴 돌기).

#ifndef TERDOC_EDIT_TEXT_SEARCH_H_
#define TERDOC_EDIT_TEXT_SEARCH_H_

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace terdoc {

// 문서 찾기 결과. AI 검색 결과(search_index.h의 SearchHit)와 이름을 나눔.
// 같은 이름의 다른 구조체가 두 곳에 있으면 한 프로그램에 정의가 둘이 되어
// C++의 단일 정의 규칙(ODR)을 어김 (GCC -flto -Wodr로 찾음)
struct TextMatch {
  std::size_t position = 0;  // 찾은 글의 첫 글자 위치
  bool wrapped = false;      // 문서 끝(또는 처음)을 지나 다시 찾았으면 true
};

// from 위치부터 뒤쪽으로 찾음. 없으면 문서 처음부터 from 앞까지 다시 찾음.
// 찾을 글이 비었거나 문서에 없으면 빈 값을 돌려줌.
std::optional<TextMatch> FindNext(const std::u32string& text,
                                  const std::u32string& query,
                                  std::size_t from);

// before 위치보다 앞에서 시작하는 것 중 가장 가까운 것을 찾음.
// 없으면 문서 끝 쪽에서 다시 찾음.
std::optional<TextMatch> FindPrevious(const std::u32string& text,
                                      const std::u32string& query,
                                      std::size_t before);

// 찾을 글이 문서에 나오는 횟수(겹치는 것도 셈)
std::size_t CountMatches(const std::u32string& text,
                         const std::u32string& query);

// position에서 시작하는 것이 몇 번째인지 (1부터 셈). 없으면 0
std::size_t MatchIndex(const std::u32string& text,
                       const std::u32string& query, std::size_t position);

// 찾을 글이 나오는 위치를 앞에서부터 모두 돌려줌. 모두 바꾸기에 쓰므로
// 겹치는 것은 세지 않음(aaa에서 aa는 0 한 곳).
std::vector<std::size_t> FindAll(const std::u32string& text,
                                 const std::u32string& query);

}  // namespace terdoc

#endif  // TERDOC_EDIT_TEXT_SEARCH_H_
