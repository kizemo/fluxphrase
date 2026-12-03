#include "harness.h"
#include "testutil.h"
#include "phrasecore/Utf8.h"
#include "phrasecore/Version.h"
#include <string>

TEST_CASE(smoke_utf8_roundtrip) {
  std::wstring original = L"你好，FluxPhrase！αβγ";
  std::string utf8 = phrasecore::WideToUtf8(original);
  std::wstring back = phrasecore::Utf8ToWide(utf8);
  CHECK_EQ(back, original);
  CHECK(utf8.size() > original.size());  // 非 ASCII 在 UTF-8 中变长
}

TEST_CASE(smoke_version_anchor) {
  CHECK_EQ(std::string(phrasecore::PhraseCoreVersion()), std::string("0.1.0-m0"));
}

TEST_CASE(smoke_fixture_root) {
  CHECK(!g_fixtureRoot.empty());
}