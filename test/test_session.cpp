#include "harness.h"
#include "testutil.h"
#include <string>
#include <vector>

#include "fluxmanager/Paths.h"
#include "fluxmanager/Session.h"
#include "phrasecore/Model.h"

namespace {

// id 一律从 Add* 的返回值捕获，绝不硬编码。
int64_t LastPhraseId(const fluxmanager::Session& s) {
  if (s.library().phrases.empty()) return -1;
  return s.library().phrases.back().id;
}

int64_t LastCategoryId(const fluxmanager::Session& s) {
  if (s.library().categories.empty()) return -1;
  return s.library().categories.back().id;
}

}  // namespace

TEST_CASE(session_add_phrase_persists_immediately) {
  const std::wstring dir = testutil::MakeTempDir(L"fp-session");
  const std::wstring path = fluxmanager::JoinPath(dir, L"phrases.yaml");
  phrasecore::Library empty;
  fluxmanager::Session s(empty, path);
  CHECK(s.AddPhrase(L"你好", L"nihao", 0));
  phrasecore::Library loaded;
  CHECK(phrasecore::LoadLibrary(path, loaded));
  CHECK_EQ(loaded.phrases.size(), (size_t)1);
  if (!loaded.phrases.empty()) {
    CHECK(loaded.phrases[0].content == L"你好");
    CHECK(loaded.phrases[0].code == L"nihao");
  }
  testutil::RemoveTree(dir);
}

TEST_CASE(session_add_phrase_sets_code) {
  const std::wstring dir = testutil::MakeTempDir(L"fp-session-code");
  const std::wstring path = fluxmanager::JoinPath(dir, L"phrases.yaml");
  phrasecore::Library empty;
  fluxmanager::Session s(empty, path);
  CHECK(s.AddPhrase(L"你好", L"nihao", 0));
  CHECK(!s.library().phrases.empty());
  if (!s.library().phrases.empty())
    CHECK(s.library().phrases[0].code == L"nihao");  // 内存里已写入
  phrasecore::Library loaded;
  CHECK(phrasecore::LoadLibrary(path, loaded));
  CHECK_EQ(loaded.phrases.size(), (size_t)1);
  if (!loaded.phrases.empty()) {
    CHECK(!loaded.phrases[0].code.empty());  // 落盘后 code 不为空
    CHECK(loaded.phrases[0].code == L"nihao");
  }
  testutil::RemoveTree(dir);
}

TEST_CASE(session_update_phrase_persists) {
  const std::wstring dir = testutil::MakeTempDir(L"fp-session-upd");
  const std::wstring path = fluxmanager::JoinPath(dir, L"phrases.yaml");
  phrasecore::Library empty;
  fluxmanager::Session s(empty, path);
  CHECK(s.AddPhrase(L"旧内容", L"old", 0));
  const int64_t id = LastPhraseId(s);
  CHECK(id > 0);
  CHECK(s.UpdatePhrase(id, L"新内容", L"new"));
  phrasecore::Library loaded;
  CHECK(phrasecore::LoadLibrary(path, loaded));
  CHECK_EQ(loaded.phrases.size(), (size_t)1);
  if (!loaded.phrases.empty()) {
    CHECK(loaded.phrases[0].content == L"新内容");
    CHECK(loaded.phrases[0].code == L"new");
  }
  testutil::RemoveTree(dir);
}

TEST_CASE(session_delete_phrase_persists) {
  const std::wstring dir = testutil::MakeTempDir(L"fp-session-del");
  const std::wstring path = fluxmanager::JoinPath(dir, L"phrases.yaml");
  phrasecore::Library empty;
  fluxmanager::Session s(empty, path);
  CHECK(s.AddPhrase(L"待删除", L"x", 0));
  const int64_t id = LastPhraseId(s);
  CHECK(id > 0);
  CHECK(s.DeletePhrase(id));
  CHECK(s.library().FindPhrase(id) == nullptr);  // 内存里也没了
  phrasecore::Library loaded;
  CHECK(phrasecore::LoadLibrary(path, loaded));
  CHECK(loaded.FindPhrase(id) == nullptr);       // 磁盘上也没了
  CHECK(loaded.phrases.empty());
  testutil::RemoveTree(dir);
}

TEST_CASE(session_add_and_rename_category_persists) {
  const std::wstring dir = testutil::MakeTempDir(L"fp-session-cat");
  const std::wstring path = fluxmanager::JoinPath(dir, L"phrases.yaml");
  phrasecore::Library empty;
  fluxmanager::Session s(empty, path);
  CHECK(s.AddCategory(L"问候", 0));
  const int64_t cat = LastCategoryId(s);
  CHECK(cat > 0);
  CHECK(s.RenameCategory(cat, L"寒暄"));
  phrasecore::Library loaded;
  CHECK(phrasecore::LoadLibrary(path, loaded));
  const phrasecore::Category* found = loaded.FindCategory(cat);
  CHECK(found != nullptr);
  if (found) CHECK(found->name == L"寒暄");
  testutil::RemoveTree(dir);
}

TEST_CASE(session_delete_category_persists) {
  const std::wstring dir = testutil::MakeTempDir(L"fp-session-catdel");
  const std::wstring path = fluxmanager::JoinPath(dir, L"phrases.yaml");
  phrasecore::Library empty;
  fluxmanager::Session s(empty, path);
  CHECK(s.AddCategory(L"问候", 0));
  const int64_t cat = LastCategoryId(s);
  CHECK(cat > 0);
  CHECK(s.AddPhrase(L"你好", L"nihao", cat));
  CHECK(s.DeleteCategory(cat));
  CHECK(s.library().FindCategory(cat) == nullptr);
  phrasecore::Library loaded;
  CHECK(phrasecore::LoadLibrary(path, loaded));
  CHECK(loaded.FindCategory(cat) == nullptr);  // 磁盘上分类已消失
  CHECK(loaded.categories.empty());
  testutil::RemoveTree(dir);
}

TEST_CASE(session_visible_filters_by_selected_category) {
  const std::wstring dir = testutil::MakeTempDir(L"fp-session-vis");
  const std::wstring path = fluxmanager::JoinPath(dir, L"phrases.yaml");
  phrasecore::Library lib;
  const int64_t cat_a = lib.AddCategory(L"问候", 0).id;
  lib.AddPhrase(L"你好", cat_a);
  lib.AddPhrase(L"早上好", cat_a);
  lib.AddPhrase(L"收到", 0);
  fluxmanager::Session s(lib, path);
  s.SetSelectedCategory(cat_a);
  CHECK_EQ(s.visible().size(), (size_t)2);  // 只含选中分类的两条
  bool all_in_cat = true;
  for (const phrasecore::Phrase* p : s.visible())
    if (p->category_id != cat_a) all_in_cat = false;
  CHECK(all_in_cat);
  s.SetSearch(L"早");  // 搜索只留匹配内容
  CHECK_EQ(s.visible().size(), (size_t)1);
  if (!s.visible().empty()) CHECK(s.visible()[0]->content == L"早上好");
  testutil::RemoveTree(dir);
}

TEST_CASE(session_save_failure_rolls_back_memory) {
  const std::wstring dir = testutil::MakeTempDir(L"fp-session-fail");
  const std::wstring path = fluxmanager::JoinPath(dir, L"phrases.yaml");
  phrasecore::Library empty;
  fluxmanager::Session s(empty, path);
  s.SetSaveFn([](const phrasecore::Library&, std::wstring* err) {
    *err = L"disk full";
    return false;
  });
  CHECK(!s.AddPhrase(L"x", L"", 0));
  CHECK(s.library().phrases.empty());  // 内存回滚
  CHECK(s.visible().empty());
  CHECK(s.last_error() == L"disk full");
  testutil::RemoveTree(dir);
}

TEST_CASE(session_search_overrides_category_filter) {
  const std::wstring dir = testutil::MakeTempDir(L"fp-session-search");
  const std::wstring path = fluxmanager::JoinPath(dir, L"phrases.yaml");
  phrasecore::Library lib;
  const int64_t cat_a = lib.AddCategory(L"问候", 0).id;
  lib.AddPhrase(L"你好", cat_a);
  lib.AddPhrase(L"收到", 0);
  fluxmanager::Session s(lib, path);
  s.SetSelectedCategory(cat_a);
  CHECK_EQ(s.visible().size(), (size_t)1);
  if (!s.visible().empty()) CHECK(s.visible()[0]->content == L"你好");
  s.SetSearch(L"收");  // 搜索命中另一分类 ⇒ 覆盖分类过滤
  CHECK_EQ(s.visible().size(), (size_t)1);
  if (!s.visible().empty()) CHECK(s.visible()[0]->content == L"收到");
  s.SetSearch(L"");  // 清空搜索 ⇒ 回到分类过滤
  CHECK_EQ(s.visible().size(), (size_t)1);
  if (!s.visible().empty()) CHECK(s.visible()[0]->content == L"你好");
  testutil::RemoveTree(dir);
}

TEST_CASE(session_view_state_does_not_save) {
  const std::wstring dir = testutil::MakeTempDir(L"fp-session-view");
  const std::wstring path = fluxmanager::JoinPath(dir, L"phrases.yaml");
  phrasecore::Library lib;
  const int64_t cat_a = lib.AddCategory(L"问候", 0).id;
  lib.AddPhrase(L"你好", cat_a);
  lib.AddPhrase(L"收到", 0);
  fluxmanager::Session s(lib, path);
  int saves = 0;
  s.SetSaveFn([&saves](const phrasecore::Library&, std::wstring*) {
    ++saves;
    return true;
  });
  CHECK_EQ(s.visible().size(), (size_t)2);  // 初始可见全部
  s.SetSelectedCategory(cat_a);             // 视图态：只看分类 A
  CHECK_EQ(s.visible().size(), (size_t)1);
  if (!s.visible().empty()) CHECK(s.visible()[0]->content == L"你好");
  s.SetSelectedCategory(0);                 // 视图态：只看默认分类
  CHECK_EQ(s.visible().size(), (size_t)1);
  if (!s.visible().empty()) CHECK(s.visible()[0]->content == L"收到");
  s.SetSearch(L"你好");                     // 视图态：搜索覆盖分类过滤
  CHECK_EQ(s.visible().size(), (size_t)1);
  if (!s.visible().empty()) CHECK(s.visible()[0]->content == L"你好");
  CHECK_EQ(saves, 0);                       // 纯视图态绝不落盘
  testutil::RemoveTree(dir);
}

TEST_CASE(session_search_and_category_compose) {
  const std::wstring dir = testutil::MakeTempDir(L"fp-session-compose");
  const std::wstring path = fluxmanager::JoinPath(dir, L"phrases.yaml");
  phrasecore::Library lib;
  const int64_t cat_a = lib.AddCategory(L"问候", 0).id;
  const int64_t cat_b = lib.AddCategory(L"工作", 0).id;
  lib.AddPhrase(L"你好", cat_a);
  lib.AddPhrase(L"早上好", cat_a);
  lib.AddPhrase(L"周报", cat_b);
  fluxmanager::Session s(lib, path);
  s.SetSelectedCategory(cat_a);
  CHECK_EQ(s.visible().size(), (size_t)2);  // 分类 A 下两条
  s.SetSearch(L"早上好");
  CHECK_EQ(s.visible().size(), (size_t)1);  // 分类过滤 + 关键词 = 1 条
  if (!s.visible().empty()) CHECK(s.visible()[0]->content == L"早上好");
  s.SetSearch(L"");
  CHECK_EQ(s.visible().size(), (size_t)2);  // 清空搜索回到分类 A 两条
  testutil::RemoveTree(dir);
}
