#include "harness.h"
#include "testutil.h"
#include "phrasecore/Search.h"
#include <string>

// loaded id-0 分类行夹具（Task 5 minor② 酌情纳入）：
// library.yaml 可含 id=0 分类行（SaveLibrary 全量写、LoadLibrary 不过滤），
// 搜索 guard（Search.cpp:22 p.category_id != 0）必须仍不让默认分类贡献名字。
// fresh 夹具下删 guard 行为等价（FindCategory(0)=nullptr），故必须走保存→加载。
TEST_CASE(search_guard_loaded_id0_category_row) {
  phrasecore::Library lib;
  phrasecore::Category zero;
  zero.id = 0;
  zero.name = L"默认";
  zero.parent_id = 0;
  zero.sort = 1;
  lib.categories.push_back(zero);
  lib.AddPhrase(L"你好", 0);  // content 不含「默认」
  std::wstring path = testutil::FixturePath(L"_tmp_search_guard_lib.yaml");
  CHECK(phrasecore::SaveLibrary(path, lib));
  phrasecore::Library loaded;
  CHECK(phrasecore::LoadLibrary(path, loaded));
  CHECK(loaded.FindCategory(0) != nullptr);  // id-0 行确实被加载保留
  auto hits = phrasecore::SearchPhrases(loaded, L"默认", -1);
  CHECK(hits.empty());  // guard 生效：loaded id-0 行不贡献分类名
  DeleteFileW(path.c_str());
}
