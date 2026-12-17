// 검색·분류용 토큰 나누기(한글 2-gram, 영문 단어, 초성)를 확인함.

#include <algorithm>
#include <string>
#include <vector>

#include "ai/tokenizer.h"
#include "test_runner.h"
#include "text/utf8.h"

using terdoc::Choseong;
using terdoc::IsChoseongQuery;
using terdoc::Tokenize;

namespace {

using Strings = std::vector<std::string>;

// 두 토큰 목록에 함께 들어 있는 토큰
Strings Shared(const Strings& a, const Strings& b) {
  Strings shared;
  for (const std::string& token : a) {
    if (std::find(b.begin(), b.end(), token) != b.end()) {
      shared.push_back(token);
    }
  }
  return shared;
}

}  // namespace

TEST(Tokenizer, SplitsHangulIntoSyllableBigrams) {
  EXPECT_EQ(Tokenize("디스크가 가득 참"),
            Strings({"디스", "스크", "크가", "가득", "참"}));
}

TEST(Tokenizer, ParticlesStillShareBigrams) {
  // 형태소 분석 없이도 조사만 다른 낱말이 같은 토큰을 가짐
  EXPECT_EQ(Shared(Tokenize("디스크가"), Tokenize("디스크를")),
            Strings({"디스", "스크"}));
  EXPECT_EQ(Shared(Tokenize("연결이 끊김"), Tokenize("연결을 끊음")),
            Strings({"연결"}));
}

TEST(Tokenizer, LowercasesEnglishWordsAndNumbers) {
  EXPECT_EQ(Tokenize("Disk /var 98% OOMKilled"),
            Strings({"disk", "var", "98", "oomkilled"}));
  EXPECT_EQ(Tokenize("HTTP_502 error"), Strings({"http_502", "error"}));
}

TEST(Tokenizer, SplitsMixedHangulAndEnglish) {
  EXPECT_EQ(Tokenize("nginx가 502를 냄"),
            Strings({"nginx", "가", "502", "를", "냄"}));
}

TEST(Tokenizer, AddsUnigramsWhenAsked) {
  EXPECT_EQ(Tokenize("장애", true), Strings({"장애", "장", "애"}));
  EXPECT_EQ(Tokenize("장애", false), Strings({"장애"}));
}

TEST(Tokenizer, IgnoresPunctuationAndEmptyText) {
  EXPECT_EQ(Tokenize(""), Strings{});
  EXPECT_EQ(Tokenize("... -- !!"), Strings{});
  EXPECT_EQ(Tokenize("(원인)"), Strings({"원인"}));
}

TEST(Tokenizer, ExtractsChoseong) {
  EXPECT_EQ(Choseong("디스크 용량"), std::string("ㄷㅅㅋ ㅇㄹ"));
  EXPECT_EQ(Choseong("DB 장애"), std::string("DB ㅈㅇ"));
  EXPECT_EQ(Choseong("까닭"), std::string("ㄲㄷ"));
}

TEST(Tokenizer, DetectsChoseongQuery) {
  EXPECT_TRUE(IsChoseongQuery("ㄷㅅㅋ"));
  EXPECT_TRUE(IsChoseongQuery("ㄷㅅㅋ ㅇㄹ"));
  EXPECT_FALSE(IsChoseongQuery("ㄷ"));       // 하나로는 너무 많이 걸림
  EXPECT_FALSE(IsChoseongQuery("디스크"));
  EXPECT_FALSE(IsChoseongQuery("ㄷㅅㅋ 장애"));
}

TEST(Tokenizer, ForEachTokenGivesSameTokensInOrder) {
  for (const std::string text :
       {"디스크가 가득 참", "Disk /var 98%가 됨", "가", "", "로그 abc_1 줄"}) {
    for (bool unigrams : {false, true}) {
      Strings visited;
      terdoc::ForEachToken(text, unigrams, [&](const std::string& token) {
        visited.push_back(token);
      });
      EXPECT_EQ(visited, Tokenize(text, unigrams));
      // 글자 배열로 넣어도 같은 토큰
      const std::vector<terdoc::CodePoint> chars = terdoc::DecodeUtf8(text);
      Strings from_chars;
      terdoc::ForEachToken(std::u32string(chars.begin(), chars.end()), unigrams,
                           [&](const std::string& token) {
                             from_chars.push_back(token);
                           });
      EXPECT_EQ(from_chars, visited);
    }
  }
}
