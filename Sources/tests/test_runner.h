// 외부 프레임워크 없이 만든 작은 테스트 도구.
// TEST로 테스트를 등록하고, EXPECT_EQ, EXPECT_TRUE, EXPECT_FALSE로 결과를 확인함.
// 실패해도 그 테스트는 끝까지 실행되고, 마지막에 통과한 개수를 보여 줌.

#ifndef TERDOC_TESTS_TEST_RUNNER_H_
#define TERDOC_TESTS_TEST_RUNNER_H_

#include <cstddef>
#include <sstream>
#include <string>
#include <vector>

namespace terdoc {
namespace testing {

using TestBody = void (*)();

struct TestCase {
  std::string suite;
  std::string name;
  TestBody body;
};

// 등록된 테스트 목록. 함수 안의 정적 변수로 두어 전역 객체의 초기화 순서 문제를 피함.
std::vector<TestCase>& Registry();

// 전역 객체가 만들어질 때 테스트를 목록에 추가함.
class Registrar {
 public:
  Registrar(const char* suite, const char* name, TestBody body);
};

// 실패를 기록하고 위치와 내용을 출력함.
void ReportFailure(const char* file, int line, const std::string& message);

// 값을 사람이 읽을 수 있는 문자열로 바꿈. 같은 이름의 함수를 자료형별로 중복 정의함.
std::string Describe(const std::string& value);
std::string Describe(const char* value);
std::string Describe(char32_t value);
std::string Describe(bool value);

template <typename T>
std::string Describe(const T& value) {
  std::ostringstream out;
  out << value;
  return out.str();
}

template <typename T>
std::string Describe(const std::vector<T>& values) {
  std::string out = "{";
  for (std::size_t i = 0; i < values.size(); ++i) {
    if (i > 0) out += ", ";
    out += Describe(values[i]);
  }
  return out + "}";
}

template <typename A, typename B>
void ExpectEq(const A& actual, const B& expected, const char* actual_text,
              const char* expected_text, const char* file, int line) {
  if (actual == expected) return;
  ReportFailure(file, line,
                std::string(actual_text) + " == " + expected_text +
                    "\n    실제값: " + Describe(actual) +
                    "\n    기대값: " + Describe(expected));
}

void ExpectTrue(bool condition, const char* condition_text, const char* file,
                int line);

// filter가 비어 있지 않으면 이름에 filter가 들어간 테스트만 실행함.
// 실패한 테스트 수를 반환함.
int RunAllTests(const std::string& filter);

}  // namespace testing
}  // namespace terdoc

#define TERDOC_TEST_FUNCTION(suite, name) suite##_##name##_Test

#define TEST(suite, name)                                               \
  static void TERDOC_TEST_FUNCTION(suite, name)();                      \
  static ::terdoc::testing::Registrar suite##_##name##_registrar(       \
      #suite, #name, &TERDOC_TEST_FUNCTION(suite, name));               \
  static void TERDOC_TEST_FUNCTION(suite, name)()

#define EXPECT_EQ(actual, expected)                                     \
  ::terdoc::testing::ExpectEq((actual), (expected), #actual, #expected, \
                              __FILE__, __LINE__)

#define EXPECT_TRUE(condition) \
  ::terdoc::testing::ExpectTrue((condition), #condition, __FILE__, __LINE__)

#define EXPECT_FALSE(condition)                                       \
  ::terdoc::testing::ExpectTrue(!(condition), "!(" #condition ")",    \
                                __FILE__, __LINE__)

#endif  // TERDOC_TESTS_TEST_RUNNER_H_
