// 문서 안에서 글 찾기(다음, 이전, 한 바퀴 돌기, 개수)를 확인함.

#include <cstddef>
#include <string>
#include <vector>

#include "edit/text_search.h"
#include "test_runner.h"

using terdoc::CountMatches;
using terdoc::FindAll;
using terdoc::FindNext;
using terdoc::FindPrevious;
using terdoc::MatchIndex;

TEST(TextSearch, FindsNextFromPosition) {
  const std::u32string text = U"장애 보고서와 장애 원인";
  auto hit = FindNext(text, U"장애", 0);
  EXPECT_TRUE(hit.has_value());
  EXPECT_EQ(hit->position, std::size_t{0});
  EXPECT_FALSE(hit->wrapped);
  hit = FindNext(text, U"장애", 2);  // 첫 번째 다음부터
  EXPECT_EQ(hit->position, std::size_t{8});
  EXPECT_FALSE(hit->wrapped);
}

TEST(TextSearch, WrapsToStartAfterLastMatch) {
  const std::u32string text = U"장애 보고서와 장애 원인";
  const auto hit = FindNext(text, U"장애", 10);
  EXPECT_TRUE(hit.has_value());
  EXPECT_EQ(hit->position, std::size_t{0});
  EXPECT_TRUE(hit->wrapped);
}

TEST(TextSearch, FindsPreviousAndWrapsToEnd) {
  const std::u32string text = U"a-b-a-b";
  auto hit = FindPrevious(text, U"a", 4);
  EXPECT_EQ(hit->position, std::size_t{0});
  EXPECT_FALSE(hit->wrapped);
  hit = FindPrevious(text, U"a", 0);  // 처음보다 앞은 없으므로 끝 쪽에서
  EXPECT_EQ(hit->position, std::size_t{4});
  EXPECT_TRUE(hit->wrapped);
  hit = FindPrevious(text, U"b", 3);
  EXPECT_EQ(hit->position, std::size_t{2});
}

TEST(TextSearch, ReturnsNothingWhenMissingOrEmpty) {
  const std::u32string text = U"터독터독";
  EXPECT_FALSE(FindNext(text, U"문서", 0).has_value());
  EXPECT_FALSE(FindPrevious(text, U"문서", 4).has_value());
  EXPECT_FALSE(FindNext(text, U"", 0).has_value());
  EXPECT_FALSE(FindNext(U"", U"a", 0).has_value());
  EXPECT_FALSE(FindNext(text, U"터독터독터독", 0).has_value());
  // from이 문서 길이를 넘어도 안전하게 처음부터 찾음
  EXPECT_EQ(FindNext(text, U"독", 100)->position, std::size_t{1});
}

TEST(TextSearch, CountsMatchesAndTellsIndex) {
  const std::u32string text = U"독 터독 터독\n독";
  EXPECT_EQ(CountMatches(text, U"독"), std::size_t{4});
  EXPECT_EQ(CountMatches(text, U"터독"), std::size_t{2});
  EXPECT_EQ(CountMatches(text, U""), std::size_t{0});
  EXPECT_EQ(MatchIndex(text, U"터독", 5), std::size_t{2});
  EXPECT_EQ(MatchIndex(text, U"독", 0), std::size_t{1});
  EXPECT_EQ(MatchIndex(text, U"터독", 0), std::size_t{0});  // 그 자리에 없음
  EXPECT_EQ(CountMatches(U"aaa", U"aa"), std::size_t{2});  // 겹친 것도 셈
}

TEST(TextSearch, FindsAllWithoutOverlap) {
  const std::vector<std::size_t> found = FindAll(U"장애 보고서와 장애", U"장애");
  EXPECT_EQ(found.size(), std::size_t{2});
  EXPECT_EQ(found[0], std::size_t{0});
  EXPECT_EQ(found[1], std::size_t{8});
  // 모두 바꾸기에서 겹친 곳을 두 번 바꾸지 않도록 겹치는 것은 건너뜀
  EXPECT_EQ(FindAll(U"aaa", U"aa").size(), std::size_t{1});
  EXPECT_TRUE(FindAll(U"aaa", U"").empty());
  EXPECT_TRUE(FindAll(U"aaa", U"b").empty());
}
