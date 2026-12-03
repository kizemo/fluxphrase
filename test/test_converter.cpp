#include "harness.h"
#include "testutil.h"
#include "phrasecore/Converter.h"
#include "phrasecore/FluxingCodec.h"
#include <algorithm>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

// 往返比较用：两侧都过滤空 text、排序、去重（防真实文件重复条目误判）。
static std::vector<std::pair<std::wstring, std::wstring>> NormalizedPairs(
    const std::vector<phrasecore::FluxingPhrase>& v) {
  std::vector<std::pair<std::wstring, std::wstring>> out;
  for (const auto& p : v)
    if (!p.text.empty()) out.emplace_back(p.text, p.category);
  std::sort(out.begin(), out.end());
  out.erase(std::unique(out.begin(), out.end()), out.end());
  return out;
}

TEST_CASE(converter_import_basic_counts) {
  phrasecore::Library lib;
  std::vector<phrasecore::FluxingPhrase> src = {
      {L"你好", L"问候"}, {L"早上好", L"问候"}, {L"收到", L"工作"},
      {L"谢谢", L""},     {L"", L"问候"},       {L"你好", L"问候"}};
  auto r = phrasecore::ImportFluxing(lib, src);
  CHECK_EQ(r.imported, 4);
  CHECK_EQ(r.skipped_empty, 1);
  CHECK_EQ(r.skipped_duplicate, 1);
  CHECK_EQ(r.categories_created, 2);
  CHECK_EQ(lib.phrases.size(), (size_t)4);
  for (const auto& p : lib.phrases) CHECK(p.code.empty());  // code 无来源
  auto* cat = lib.FindCategoryByName(L"问候");
  CHECK(cat != nullptr);
  CHECK_EQ(cat->parent_id, (int64_t)0);  // 新建顶级
  // 原文件顺序 → sort
  CHECK_EQ(lib.phrases[0].sort, 1);
  CHECK_EQ(lib.phrases[1].sort, 2);
}

TEST_CASE(converter_export_flatten_leaf_name_and_order) {
  phrasecore::Library lib;
  int64_t work_id = lib.AddCategory(L"工作", 0).id;
  int64_t mail_id = lib.AddCategory(L"邮件", work_id).id;  // 二级
  lib.AddPhrase(L"会议通知", mail_id);
  lib.AddPhrase(L"周报", work_id);
  lib.AddPhrase(L"谢谢", 0);
  auto out = phrasecore::ExportFluxing(lib);
  CHECK_EQ(out.size(), (size_t)3);
  CHECK_EQ(out[0].text, L"谢谢");       // 默认分类先
  CHECK(out[0].category.empty());       // 默认分类写空
  CHECK_EQ(out[1].text, L"周报");       // 工作 sort=1,id 小
  CHECK_EQ(out[1].category, L"工作");
  CHECK_EQ(out[2].text, L"会议通知");   // 邮件叶子名（不带父级路径）
  CHECK_EQ(out[2].category, L"邮件");
}

TEST_CASE(converter_orphan_phrase_not_exported) {
  phrasecore::Library lib;
  lib.AddPhrase(L"正常", 0);
  phrasecore::Phrase orphan;
  orphan.id = lib.AllocId();
  orphan.content = L"孤儿";
  orphan.category_id = 999;  // 分类表无此行
  lib.phrases.push_back(orphan);
  auto out = phrasecore::ExportFluxing(lib);
  CHECK_EQ(out.size(), (size_t)1);
  CHECK_EQ(out[0].text, L"正常");
}

TEST_CASE(converter_roundtrip_multiset) {
  std::vector<phrasecore::FluxingPhrase> src = {
      {L"你好", L"问候"}, {L"你好", L"问候"},  // 重复
      {L"早上好", L"问候"}, {L"谢谢", L""}, {L"", L"工作"}};
  phrasecore::Library lib;
  phrasecore::ImportFluxing(lib, src);
  auto exported = phrasecore::ExportFluxing(lib);
  CHECK_EQ(NormalizedPairs(src), NormalizedPairs(exported));
}

TEST_CASE(converter_sample_fixture) {
  std::wstring path = testutil::FixturePath(L"sample-phrases.yaml");
  CHECK(testutil::FileExists(path));
  std::vector<phrasecore::FluxingPhrase> src;
  CHECK(phrasecore::LoadFluxingYaml(path, src));
  CHECK_EQ(src.size(), (size_t)4);
  phrasecore::Library lib;
  auto r = phrasecore::ImportFluxing(lib, src);
  CHECK_EQ(r.imported, 4);
  CHECK_EQ(r.categories_created, 2);
  auto out = phrasecore::ExportFluxing(lib);
  CHECK_EQ(out.size(), (size_t)4);
  CHECK_EQ(out[0].text, L"谢谢");  // 导出首条 = 无分类短语
  CHECK(out[0].category.empty());
  CHECK_EQ(NormalizedPairs(src), NormalizedPairs(out));
}

TEST_CASE(converter_real_sample_roundtrip_or_skip) {
  std::wstring path = testutil::FixturePath(L"real-phrases-sample.yaml");
  if (!testutil::FileExists(path)) {
    std::printf("[SKIP] real-phrases-sample.yaml absent (Task 9 copies it if available)\n");
    return;  // 不判失败
  }
  std::vector<phrasecore::FluxingPhrase> src;
  CHECK(phrasecore::LoadFluxingYaml(path, src));
  phrasecore::Library lib;
  phrasecore::ImportFluxing(lib, src);
  auto out = phrasecore::ExportFluxing(lib);
  CHECK_EQ(NormalizedPairs(src), NormalizedPairs(out));
}
