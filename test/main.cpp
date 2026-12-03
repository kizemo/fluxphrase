#include "harness.h"
#include <cstdio>
#include <string>

// argv[1] = 夹具根目录（宽字符）。默认相对仓库根的 test\fixtures。
std::wstring g_fixtureRoot = L"test\\fixtures";

int wmain(int argc, wchar_t* argv[]) {
  if (argc > 1) g_fixtureRoot = argv[1];
  int failed = 0;
  for (auto& tc : harness::Registry()) {
    harness::FailureCount() = 0;
    std::printf("[RUN ] %s\n", tc.name.c_str());
    tc.fn();
    if (harness::FailureCount() > 0) {
      ++failed;
      std::printf("[FAIL] %s (%d checks)\n", tc.name.c_str(), harness::FailureCount());
    } else {
      std::printf("[ OK ] %s\n", tc.name.c_str());
    }
  }
  std::printf("== %zu tests, %d failed ==\n", harness::Registry().size(), failed);
  return failed == 0 ? 0 : 1;
}