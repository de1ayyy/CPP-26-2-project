#include "test_runner.h"

#include <cmath>
#include <cstdio>
#include <iostream>

namespace terdoc {
namespace testing {
namespace {

// 지금 실행 중인 테스트에서 나온 실패 수
int current_failures = 0;
bool verbose_mode = false;

}  // namespace

std::vector<TestCase>& Registry() {
  static std::vector<TestCase> tests;
  return tests;
}

Registrar::Registrar(const char* suite, const char* name, TestBody body) {
  Registry().push_back({suite, name, body});
}

void ReportFailure(const char* file, int line, const std::string& message) {
  ++current_failures;
  std::cout << file << ":" << line << ": 실패\n    " << message << "\n";
}

void ReportPass(const std::string& message) {
  std::cout << "    [통과] " << message << "\n";
}

bool Verbose() { return verbose_mode; }

std::string Describe(const std::string& value) { return "\"" + value + "\""; }

std::string Describe(const char* value) { return Describe(std::string(value)); }

std::string Describe(char32_t value) {
  char buffer[16];
  std::snprintf(buffer, sizeof(buffer), "U+%04X",
                static_cast<unsigned int>(value));
  return buffer;
}

std::string Describe(bool value) { return value ? "true" : "false"; }

void ExpectNear(double actual, double expected, double tolerance,
                const char* actual_text, const char* file, int line) {
  char values[96];
  std::snprintf(values, sizeof(values), "%.6g (허용 오차 %.0e)", expected,
                tolerance);
  char actual_value[32];
  std::snprintf(actual_value, sizeof(actual_value), "%.6g", actual);
  if (std::fabs(actual - expected) <= tolerance) {
    if (verbose_mode) {
      ReportPass(std::string(actual_text) + "\n        기대값: " + values +
                 "\n        실제값: " + actual_value);
    }
    return;
  }
  ReportFailure(file, line,
                std::string(actual_text) + "\n    실제값: " + actual_value +
                    "\n    기대값: " + values);
}

void ExpectTrue(bool condition, const char* condition_text, const char* file,
                int line) {
  if (!condition) {
    ReportFailure(file, line, condition_text);
  } else if (verbose_mode) {
    ReportPass(condition_text);
  }
}

int RunAllTests(const std::string& filter, bool verbose) {
  verbose_mode = verbose;
  int passed = 0;
  std::vector<std::string> failed;
  for (const TestCase& test : Registry()) {
    const std::string full_name = test.suite + "." + test.name;
    if (!filter.empty() && full_name.find(filter) == std::string::npos) {
      continue;
    }
    std::cout << "[ RUN      ] " << full_name << "\n";
    current_failures = 0;
    test.body();
    if (current_failures == 0) {
      std::cout << "[       OK ] " << full_name << "\n";
      ++passed;
    } else {
      std::cout << "[  FAILED  ] " << full_name << "\n";
      failed.push_back(full_name);
    }
  }

  const int total = passed + static_cast<int>(failed.size());
  std::cout << "\n테스트 " << total << "개 중 " << passed << "개 통과\n";
  for (const std::string& name : failed) {
    std::cout << "[  FAILED  ] " << name << "\n";
  }
  return static_cast<int>(failed.size());
}

}  // namespace testing
}  // namespace terdoc
