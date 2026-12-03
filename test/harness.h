#pragma once
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

namespace harness {

struct TestCase {
  std::string name;
  std::function<void()> fn;
};

inline std::vector<TestCase>& Registry() {
  static std::vector<TestCase> reg;
  return reg;
}

inline int& FailureCount() {
  static int count = 0;
  return count;
}

struct Registrar {
  Registrar(const char* name, std::function<void()> fn) {
    Registry().push_back({name, std::move(fn)});
  }
};

inline void ReportFailure(const char* file, int line, const char* expr) {
  ++FailureCount();
  std::printf("  FAIL %s:%d: %s\n", file, line, expr);
}

}  // namespace harness

#define TEST_CASE(name)                                        \
  static void name();                                          \
  static ::harness::Registrar reg_##name(#name, name);         \
  static void name()

#define CHECK(expr)                                            \
  do {                                                         \
    if (!(expr)) ::harness::ReportFailure(__FILE__, __LINE__, #expr); \
  } while (0)

#define CHECK_EQ(a, b)                                         \
  do {                                                         \
    if (!((a) == (b)))                                         \
      ::harness::ReportFailure(__FILE__, __LINE__, #a " == " #b); \
  } while (0)