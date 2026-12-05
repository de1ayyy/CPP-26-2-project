// 테스트 프로그램의 시작점.
//   terdoc_tests                 모든 테스트 실행
//   terdoc_tests Utf8            이름에 "Utf8"이 들어간 테스트만 실행
//   terdoc_tests --verbose Utf8  통과한 확인도 식, 기대값, 실제값을 모두 출력

#include <string>

#include "test_runner.h"

#ifdef _WIN32
#include <windows.h>
#endif

int main(int argc, char* argv[]) {
#ifdef _WIN32
  SetConsoleOutputCP(CP_UTF8);  // 한글 결과가 깨지지 않도록 UTF-8로 출력함
#endif
  std::string filter;
  bool verbose = false;
  for (int i = 1; i < argc; ++i) {
    const std::string arg = argv[i];
    if (arg == "--verbose" || arg == "-v") {
      verbose = true;
    } else {
      filter = arg;
    }
  }
  return terdoc::testing::RunAllTests(filter, verbose) == 0 ? 0 : 1;
}
