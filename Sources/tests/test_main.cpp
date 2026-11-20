// 테스트 프로그램의 시작점.
//   terdoc_tests          모든 테스트 실행
//   terdoc_tests Utf8     이름에 "Utf8"이 들어간 테스트만 실행

#include <string>

#include "test_runner.h"

#ifdef _WIN32
#include <windows.h>
#endif

int main(int argc, char* argv[]) {
#ifdef _WIN32
  SetConsoleOutputCP(CP_UTF8);  // 한글 결과가 깨지지 않도록 UTF-8로 출력함
#endif
  const std::string filter = argc > 1 ? argv[1] : "";
  return terdoc::testing::RunAllTests(filter) == 0 ? 0 : 1;
}
