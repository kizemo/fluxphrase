#include "harness.h"
#include "testutil.h"
#include <sstream>
#include <string>
#include <vector>
#include "phrasecore/Model.h"

namespace {
struct TwoCategories {
  phrasecore::Library lib;
  int64_t greet_category = 0;
  int64_t work_category = 0;
  int64_t hello_phrase = 0;
  int64_t morning_phrase = 0;
  int64_t received_phrase = 0;
};

// 分类先分配，因此分类 id 为 1/2、短语 id 为 3/4/5；这里不硬编码 id，
// 统一用 Add* 返回值，避免分配顺序变化时解引用空指针。
TwoCategories MakeTwoCategories() {
  TwoCategories t;
  t.greet_category = t.lib.AddCategory(L"问候", 0).id;
  t.work_category = t.lib.AddCategory(L"工作", 0).id;
  t.hello_phrase = t.lib.AddPhrase(L"你好", t.greet_category).id;
  t.morning_phrase = t.lib.AddPhrase(L"早上好", t.greet_category).id;
  t.received_phrase = t.lib.AddPhrase(L"收到", t.work_category).id;
  return t;
}

std::string Serialize(const phrasecore::Library& lib) {
  std::ostringstream oss;
  phrasecore::WriteLibraryYaml(oss, lib);
  CHECK(phrasecore::CommitStream(oss));
  return oss.str();
}

int SortOfPhrase(const phrasecore::Library& lib, int64_t id) {
  const phrasecore::Phrase* p = lib.FindPhrase(id);
  CHECK(p != nullptr);
  return p ? p->sort : -1;
}

int SortOfCategory(const phrasecore::Library& lib, int64_t id) {
  const phrasecore::Category* c = lib.FindCategory(id);
  CHECK(c != nullptr);
  return c ? c->sort : -1;
}
}  // namespace

TEST_CASE(reorder_phrases_rewrites_one_based_sort) {
  auto t = MakeTwoCategories();
  CHECK(t.lib.ReorderPhrases(t.greet_category,
                              {t.morning_phrase, t.hello_phrase}));
  CHECK_EQ(SortOfPhrase(t.lib, t.morning_phrase), 1);
  CHECK_EQ(SortOfPhrase(t.lib, t.hello_phrase), 2);
  CHECK_EQ(SortOfPhrase(t.lib, t.received_phrase), 1);  // 其他分类不受影响
}

TEST_CASE(reorder_phrases_rejects_non_permutation) {
  auto t = MakeTwoCategories();
  const std::string before = Serialize(t.lib);
  CHECK(!t.lib.ReorderPhrases(t.greet_category, {t.morning_phrase}));  // 缺失
  CHECK(!t.lib.ReorderPhrases(t.greet_category,
                              {t.hello_phrase, t.hello_phrase}));  // 重复
  CHECK(!t.lib.ReorderPhrases(t.greet_category,
                              {t.morning_phrase, 99}));  // 越界
  CHECK(!t.lib.ReorderPhrases(
      t.greet_category,
      {t.morning_phrase, t.received_phrase}));  // 他分类成员
  CHECK(Serialize(t.lib) == before);            // 失败不改库
}

TEST_CASE(reorder_phrases_empty_scope) {
  auto t = MakeTwoCategories();
  CHECK(t.lib.ReorderPhrases(77, {}));  // 空 scope + 空序列 = 合法 no-op
  CHECK(!t.lib.ReorderPhrases(77, {t.hello_phrase}));  // 空 scope + 非空 = 拒绝
}

TEST_CASE(reorder_categories_rewrites_siblings) {
  auto t = MakeTwoCategories();
  CHECK(t.lib.ReorderCategories(0, {t.work_category, t.greet_category}));
  CHECK_EQ(SortOfCategory(t.lib, t.work_category), 1);
  CHECK_EQ(SortOfCategory(t.lib, t.greet_category), 2);
  const std::string before = Serialize(t.lib);
  CHECK(!t.lib.ReorderCategories(0, {t.work_category}));
  CHECK(Serialize(t.lib) == before);  // 失败不改库
}

TEST_CASE(reorder_all_phrases_rewrites_global_order) {
  auto t = MakeTwoCategories();
  CHECK(t.lib.ReorderAllPhrases(
      {t.received_phrase, t.morning_phrase, t.hello_phrase}));
  CHECK_EQ(SortOfPhrase(t.lib, t.received_phrase), 1);
  CHECK_EQ(SortOfPhrase(t.lib, t.morning_phrase), 2);
  CHECK_EQ(SortOfPhrase(t.lib, t.hello_phrase), 3);
}

TEST_CASE(reorder_all_phrases_rejects_non_permutation) {
  auto t = MakeTwoCategories();
  const std::string before = Serialize(t.lib);
  CHECK(!t.lib.ReorderAllPhrases({t.hello_phrase, t.morning_phrase}));  // 缺失
  CHECK(!t.lib.ReorderAllPhrases(
      {t.hello_phrase, t.hello_phrase, t.morning_phrase}));  // 重复
  CHECK(!t.lib.ReorderAllPhrases(
      {t.hello_phrase, t.morning_phrase, 99}));  // 越界
  CHECK(!t.lib.ReorderAllPhrases({}));         // 非空库给空序列
  CHECK(Serialize(t.lib) == before);           // 失败不改库
}

TEST_CASE(reorder_all_phrases_empty_library) {
  phrasecore::Library lib;
  CHECK(lib.ReorderAllPhrases({}));  // 空库 + 空序列 = 合法 no-op
  CHECK(!lib.ReorderAllPhrases({1}));
}

TEST_CASE(reorder_persists_through_save_load) {
  auto t = MakeTwoCategories();
  CHECK(t.lib.ReorderPhrases(t.greet_category,
                             {t.morning_phrase, t.hello_phrase}));
  std::wstring path = testutil::FixturePath(L"_tmp_reorder_lib.yaml");
  CHECK(phrasecore::SaveLibrary(path, t.lib));
  phrasecore::Library loaded;
  CHECK(phrasecore::LoadLibrary(path, loaded));
  CHECK_EQ(SortOfPhrase(loaded, t.morning_phrase), 1);
  CHECK_EQ(SortOfPhrase(loaded, t.hello_phrase), 2);
  DeleteFileW(path.c_str());
}
