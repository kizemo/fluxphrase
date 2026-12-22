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

namespace {

// 读某条目的 sort；找不到给哨兵值（比较用，避免依赖具体编号规则）。
int PhraseSort(const phrasecore::Library& lib, int64_t id) {
  const phrasecore::Phrase* p = lib.FindPhrase(id);
  return p != nullptr ? static_cast<int>(p->sort) : -999;
}

int CategorySort(const phrasecore::Library& lib, int64_t id) {
  const phrasecore::Category* c = lib.FindCategory(id);
  return c != nullptr ? static_cast<int>(c->sort) : -999;
}

}  // namespace

// D-4：传给 ReorderPhrases 的必须是被移动短语自身分类的全量成员顺序，
// 不是 visible() 的子集。「全部短语」视图下 visible 跨分类混合，正是这个坑。
TEST_CASE(session_reorder_phrases_scope_is_full_category_not_visible) {
  const std::wstring dir = testutil::MakeTempDir(L"fp-session-reorder-scope");
  const std::wstring path = fluxmanager::JoinPath(dir, L"phrases.yaml");
  phrasecore::Library lib;
  const int64_t cat_a = lib.AddCategory(L"问候", 0).id;
  const int64_t cat_b = lib.AddCategory(L"工作", 0).id;
  const int64_t p1 = lib.AddPhrase(L"你好", cat_a).id;
  const int64_t p2 = lib.AddPhrase(L"早上好", cat_a).id;
  const int64_t p3 = lib.AddPhrase(L"辛苦了", cat_a).id;
  const int64_t p_other = lib.AddPhrase(L"周报", cat_b).id;
  fluxmanager::Session s(lib, path);
  s.SetSelectedCategory(-1);  // 全部短语视图
  CHECK_EQ(s.visible().size(), (size_t)4);

  // 先落一次盘建立基线，否则「被拒即不写盘」无从验证（文件还不存在时 LoadLibrary 必假失败）。
  const std::vector<int64_t> base{p1, p2, p3};
  CHECK(s.ReorderPhrases(cat_a, base));
  phrasecore::Library disk;
  CHECK(phrasecore::LoadLibrary(path, disk));
  CHECK_EQ(disk.phrases.size(), (size_t)4);
  const int disk_sort_p1 = PhraseSort(disk, p1);

  // 坏样本：scope 缺成员 / 混入他分类成员 → 拒绝且不写盘。
  const std::vector<int64_t> partial{p2, p1};
  const std::vector<int64_t> foreign{p1, p2, p_other};
  CHECK(!s.ReorderPhrases(cat_a, partial));
  CHECK(s.last_error() == L"operation failed");
  CHECK(!s.ReorderPhrases(cat_a, foreign));
  CHECK(s.last_error() == L"operation failed");
  phrasecore::Library untouched;
  CHECK(phrasecore::LoadLibrary(path, untouched));
  CHECK_EQ(untouched.phrases.size(), (size_t)4);
  CHECK_EQ(PhraseSort(untouched, p1), disk_sort_p1);

  // 好样本：把某分类第 2 条上移，scope 给全量三条 → 成功且落盘顺序正确。
  const std::vector<int64_t> full{p2, p1, p3};
  CHECK(s.ReorderPhrases(cat_a, full));
  phrasecore::Library loaded;
  CHECK(phrasecore::LoadLibrary(path, loaded));
  CHECK(PhraseSort(loaded, p2) < PhraseSort(loaded, p1));
  CHECK(PhraseSort(loaded, p1) < PhraseSort(loaded, p3));
  // 他分类成员不受影响
  CHECK(PhraseSort(loaded, p_other) >= 0);
  testutil::RemoveTree(dir);
}

// D-5：搜索态守卫必须在 Mutate 之前——合法 scope 也得被拒，且错误串精确匹配。
TEST_CASE(session_reorder_phrases_rejected_in_search_state) {
  const std::wstring dir = testutil::MakeTempDir(L"fp-session-reorder-search");
  const std::wstring path = fluxmanager::JoinPath(dir, L"phrases.yaml");
  phrasecore::Library lib;
  const int64_t cat_a = lib.AddCategory(L"问候", 0).id;
  const int64_t p1 = lib.AddPhrase(L"你好", cat_a).id;
  const int64_t p2 = lib.AddPhrase(L"早上好", cat_a).id;
  fluxmanager::Session s(lib, path);
  s.SetSelectedCategory(cat_a);

  // 好样本：非搜索态下全量 scope 成功，先把盘上顺序定成 p2 在前。
  CHECK(s.ReorderPhrases(cat_a, (std::vector<int64_t>{p2, p1})));
  phrasecore::Library after_ok;
  CHECK(phrasecore::LoadLibrary(path, after_ok));
  CHECK(PhraseSort(after_ok, p2) < PhraseSort(after_ok, p1));

  // 变异靶：scope 完全合法，但处于搜索态 → 必须拒绝，且不得进到 Mutate。
  s.SetSearch(L"早");
  CHECK_EQ(s.visible().size(), (size_t)1);
  CHECK(!s.ReorderPhrases(cat_a, (std::vector<int64_t>{p1, p2})));
  CHECK(s.last_error() == L"搜索状态下不能排序");
  // 坏样本：非法 scope + 搜索态 → 报的是守卫错，不是排列校验错（守卫前置）。
  CHECK(!s.ReorderPhrases(cat_a, (std::vector<int64_t>{p1})));
  CHECK(s.last_error() == L"搜索状态下不能排序");
  // 盘上顺序未变（p2 仍在 p1 之前）。
  phrasecore::Library loaded;
  CHECK(phrasecore::LoadLibrary(path, loaded));
  CHECK(PhraseSort(loaded, p2) < PhraseSort(loaded, p1));
  // 内存同样未变（守卫不改任何字段）。
  CHECK(PhraseSort(s.library(), p2) < PhraseSort(s.library(), p1));
  testutil::RemoveTree(dir);
}

// 「全部短语」视图整表平铺重排：跨分类的任意排列都合法，写盘后全局顺序一致。
TEST_CASE(session_reorder_all_phrases_persists_across_categories) {
  const std::wstring dir = testutil::MakeTempDir(L"fp-session-reorder-all");
  const std::wstring path = fluxmanager::JoinPath(dir, L"phrases.yaml");
  phrasecore::Library lib;
  const int64_t cat_a = lib.AddCategory(L"问候", 0).id;
  const int64_t cat_b = lib.AddCategory(L"工作", 0).id;
  const int64_t p1 = lib.AddPhrase(L"你好", cat_a).id;
  const int64_t p2 = lib.AddPhrase(L"早上好", cat_a).id;
  const int64_t p3 = lib.AddPhrase(L"周报", cat_b).id;
  const int64_t p4 = lib.AddPhrase(L"收到", 0).id;
  fluxmanager::Session s(lib, path);
  s.SetSelectedCategory(-1);  // 全部短语视图

  // 坏样本：缺成员 / 重复 / 混入陌生 id → 拒绝（不写盘）。
  CHECK(!s.ReorderAllPhrases((std::vector<int64_t>{p1, p2, p3})));
  CHECK(!s.ReorderAllPhrases((std::vector<int64_t>{p1, p1, p2, p3})));
  CHECK(!s.ReorderAllPhrases((std::vector<int64_t>{p1, p2, p3, 99})));

  // 好样本：跨分类整表重排（把 p3 拖到 p1 之前）→ 成功且落盘全局顺序一致。
  const std::vector<int64_t> next{p3, p1, p2, p4};
  CHECK(s.ReorderAllPhrases(next));
  CHECK_EQ(PhraseSort(s.library(), p3), 1);
  CHECK_EQ(PhraseSort(s.library(), p1), 2);
  CHECK_EQ(PhraseSort(s.library(), p2), 3);
  CHECK_EQ(PhraseSort(s.library(), p4), 4);
  phrasecore::Library loaded;
  CHECK(phrasecore::LoadLibrary(path, loaded));
  CHECK_EQ(PhraseSort(loaded, p3), 1);
  CHECK_EQ(PhraseSort(loaded, p4), 4);
  // 分类归属不变（重排只动 sort）。
  CHECK(loaded.FindPhrase(p1)->category_id == cat_a);
  CHECK(loaded.FindPhrase(p3)->category_id == cat_b);
  // 可见序（全部视图按全局 (sort, id)）与新顺序一致。
  CHECK_EQ(s.visible().size(), (size_t)4);
  CHECK_EQ(s.visible()[0]->id, p3);
  CHECK_EQ(s.visible()[1]->id, p1);
  testutil::RemoveTree(dir);
}

// 与 ReorderPhrases 同构：搜索态守卫前置在 Mutate 之前（合法排列也拒绝，错误串精确匹配）。
TEST_CASE(session_reorder_all_phrases_rejected_in_search_state) {
  const std::wstring dir = testutil::MakeTempDir(L"fp-session-reorder-all-search");
  const std::wstring path = fluxmanager::JoinPath(dir, L"phrases.yaml");
  phrasecore::Library lib;
  const int64_t cat_a = lib.AddCategory(L"问候", 0).id;
  const int64_t p1 = lib.AddPhrase(L"你好", cat_a).id;
  const int64_t p2 = lib.AddPhrase(L"早上好", cat_a).id;
  fluxmanager::Session s(lib, path);
  s.SetSelectedCategory(-1);
  CHECK(s.ReorderAllPhrases((std::vector<int64_t>{p2, p1})));
  s.SetSearch(L"早");
  CHECK(!s.ReorderAllPhrases((std::vector<int64_t>{p1, p2})));
  CHECK(s.last_error() == L"搜索状态下不能排序");
  CHECK(PhraseSort(s.library(), p2) < PhraseSort(s.library(), p1));
  testutil::RemoveTree(dir);
}

// D-3：ReorderCategories 不加搜索态守卫——分类重排与短语可见性无关。
TEST_CASE(session_reorder_categories_persists) {
  const std::wstring dir = testutil::MakeTempDir(L"fp-session-reorder-cat");
  const std::wstring path = fluxmanager::JoinPath(dir, L"phrases.yaml");
  phrasecore::Library lib;
  const int64_t cat_a = lib.AddCategory(L"问候", 0).id;
  const int64_t cat_b = lib.AddCategory(L"工作", 0).id;
  const int64_t child = lib.AddCategory(L"子级", cat_a).id;
  fluxmanager::Session s(lib, path);

  // 坏样本：scope 不完整 → 拒绝。
  CHECK(!s.ReorderCategories(0, (std::vector<int64_t>{cat_b})));
  // 好样本：顶级同级全量重排，且刻意在搜索态下做（证明不受搜索态影响）。
  s.SetSelectedCategory(cat_a);
  s.SetSearch(L"问候");
  CHECK(s.ReorderCategories(0, (std::vector<int64_t>{cat_b, cat_a})));
  phrasecore::Library loaded;
  CHECK(phrasecore::LoadLibrary(path, loaded));
  CHECK(CategorySort(loaded, cat_b) < CategorySort(loaded, cat_a));
  // 子级分类不属于 parent_id=0 的 scope，顺序键不受本次重排影响。
  CHECK(loaded.FindCategory(child) != nullptr);
  CHECK(loaded.FindCategory(child)->parent_id == cat_a);
  testutil::RemoveTree(dir);
}

// 保存失败：内存与盘上都必须回滚到重排前，且错误串来自 save 层。
TEST_CASE(session_reorder_phrases_save_failure_rolls_back) {
  const std::wstring dir = testutil::MakeTempDir(L"fp-session-reorder-fail");
  const std::wstring path = fluxmanager::JoinPath(dir, L"phrases.yaml");
  phrasecore::Library lib;
  const int64_t cat_a = lib.AddCategory(L"问候", 0).id;
  const int64_t p1 = lib.AddPhrase(L"你好", cat_a).id;
  const int64_t p2 = lib.AddPhrase(L"早上好", cat_a).id;
  const int64_t p3 = lib.AddPhrase(L"辛苦了", cat_a).id;
  fluxmanager::Session s(lib, path);
  s.SetSelectedCategory(cat_a);

  // 先落一次盘，确认基线 p1 在前。
  const std::vector<int64_t> base{p1, p2, p3};
  CHECK(s.ReorderPhrases(cat_a, base));
  phrasecore::Library disk;
  CHECK(phrasecore::LoadLibrary(path, disk));
  CHECK(PhraseSort(disk, p1) < PhraseSort(disk, p2));
  const int base_sort_p1 = PhraseSort(disk, p1);

  s.SetSaveFn([](const phrasecore::Library&, std::wstring* err) {
    *err = L"disk full";
    return false;
  });
  const std::vector<int64_t> next{p3, p2, p1};
  CHECK(!s.ReorderPhrases(cat_a, next));
  CHECK(s.last_error() == L"disk full");
  // 内存回滚：p1 仍在 p3 之前。
  CHECK(PhraseSort(s.library(), p1) < PhraseSort(s.library(), p3));
  // 盘上回滚：重载后 p1 的 sort 与失败前一致。
  phrasecore::Library after;
  CHECK(phrasecore::LoadLibrary(path, after));
  CHECK_EQ(PhraseSort(after, p1), base_sort_p1);
  CHECK(PhraseSort(after, p1) < PhraseSort(after, p3));
  // 回滚后视图与库同步（RecomputeVisible 不留脏数据）。
  CHECK_EQ(s.visible().size(), (size_t)3);
  testutil::RemoveTree(dir);
}
