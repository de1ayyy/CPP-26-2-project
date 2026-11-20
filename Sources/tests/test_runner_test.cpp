// 테스트 도구 자체가 값을 올바르게 보여 주는지 확인함.

#include <string>
#include <vector>

#include "test_runner.h"

using terdoc::testing::Describe;

TEST(TestRunner, DescribesStrings) {
  EXPECT_EQ(Describe(std::string("ter.doc")), std::string("\"ter.doc\""));
  EXPECT_EQ(Describe("터독"), std::string("\"터독\""));
}

TEST(TestRunner, DescribesCharactersAsCodePoints) {
  EXPECT_EQ(Describe(U'A'), std::string("U+0041"));
  EXPECT_EQ(Describe(U'한'), std::string("U+D55C"));
}

TEST(TestRunner, DescribesNumbersBoolsAndVectors) {
  EXPECT_EQ(Describe(42), std::string("42"));
  EXPECT_EQ(Describe(true), std::string("true"));
  EXPECT_EQ(Describe(std::vector<int>{1, 2, 3}), std::string("{1, 2, 3}"));
  EXPECT_EQ(Describe(std::vector<char32_t>{U'가', U'a'}),
            std::string("{U+AC00, U+0061}"));
}
