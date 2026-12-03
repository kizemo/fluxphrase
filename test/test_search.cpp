#include "harness.h"
#include "phrasecore/Search.h"
#include <chrono>
#include <cstdio>
#include <string>
#include <utility>

static phrasecore::Library MakeSmallLib() {
  phrasecore::Library lib;
  int64_t c1_id = lib.AddCategory(L"问候", 0).id;
  int64_t c2_id = lib.AddCategory(L"工作", 0).id;
  lib.AddPhrase(L"你好", c1_id);
  lib.AddPhrase(L"早上好", c1_id);
  lib.AddPhrase(L"收到", c2_id);
  lib.AddPhrase(L"谢谢", 0);
  lib.AddPhrase(L"HELLO", 0);
  return lib;
}

TEST_CASE(search_case_insensitive_substring) {
  auto lib = MakeSmallLib();
  auto hits = phrasecore::SearchPhrases(lib, L"hello", -1);
  CHECK_EQ(hits.size(), (size_t)1);
  CHECK_EQ(hits[0]->content, L"HELLO");
  auto hits2 = phrasecore::SearchPhrases(lib, L"好", -1);
  CHECK_EQ(hits2.size(), (size_t)2);  // 你好 + 早上好
}

TEST_CASE(search_matches_real_category_name) {
  auto lib = MakeSmallLib();
  auto hits = phrasecore::SearchPhrases(lib, L"问候", -1);
  CHECK_EQ(hits.size(), (size_t)2);  // 分类名命中其成员短语
}

TEST_CASE(search_default_category_contributes_no_name) {
  auto lib = MakeSmallLib();
  auto hits = phrasecore::SearchPhrases(lib, L"默认", -1);
  CHECK(hits.empty());  // category 0 是虚拟分类，不贡献名字
}

TEST_CASE(search_category_filter) {
  auto lib = MakeSmallLib();
  auto c1 = lib.FindCategoryByName(L"问候");
  auto hits = phrasecore::SearchPhrases(lib, L"", c1->id);
  CHECK_EQ(hits.size(), (size_t)2);
  auto def = phrasecore::SearchPhrases(lib, L"", 0);
  CHECK_EQ(def.size(), (size_t)2);  // 谢谢 + HELLO
  auto all = phrasecore::SearchPhrases(lib, L"", -1);
  CHECK_EQ(all.size(), (size_t)5);
}

TEST_CASE(search_order_sort_then_id) {
  auto lib = MakeSmallLib();
  // 人为制造同 sort：直接改字段，验证 tie 时按 id 升序
  lib.phrases[0].sort = 1;
  lib.phrases[1].sort = 1;
  std::swap(lib.phrases[0], lib.phrases[2]);
  auto hits = phrasecore::SearchPhrases(lib, L"", -1);
  CHECK(hits.size() >= 2);
  bool seen_tie = false;
  for (size_t i = 1; i < hits.size(); ++i) {
    CHECK(hits[i - 1]->sort <= hits[i]->sort);
    if (hits[i - 1]->sort == hits[i]->sort) {
      CHECK(hits[i - 1]->id < hits[i]->id);
      seen_tie = true;
    }
  }
  CHECK(seen_tie);
}

TEST_CASE(search_perf_5000_within_50ms) {
  phrasecore::Library lib;
  for (int c = 0; c < 50; ++c) {
    auto& cat = lib.AddCategory(L"分类" + std::to_wstring(c), 0);
    for (int i = 0; i < 100; ++i) {
      lib.AddPhrase(L"短语" + std::to_wstring(c * 100 + i) + L"号内容", cat.id);
    }
  }
  CHECK_EQ(lib.phrases.size(), (size_t)5000);

  auto t0 = std::chrono::steady_clock::now();
  auto hits = phrasecore::SearchPhrases(lib, L"短语", -1);
  auto t1 = std::chrono::steady_clock::now();
  double ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
  std::printf("  search_all_ms=%.3f hits=%zu\n", ms, hits.size());
  CHECK_EQ(hits.size(), (size_t)5000);
  CHECK(ms <= 50.0);  // §8 硬闸门；超标即阻塞，不得放宽

  auto t2 = std::chrono::steady_clock::now();
  auto sel = phrasecore::SearchPhrases(lib, L"短语4999", -1);
  auto t3 = std::chrono::steady_clock::now();
  double ms2 = std::chrono::duration<double, std::milli>(t3 - t2).count();
  std::printf("  search_selective_ms=%.3f hits=%zu\n", ms2, sel.size());
  CHECK_EQ(sel.size(), (size_t)1);
  CHECK(ms2 <= 50.0);
}
