#include "harness.h"
#include "testutil.h"
#include "fluxmanager/ImportExport.h"
#include "fluxmanager/Paths.h"
#include "fluxmanager/Session.h"
#include "phrasecore/LibraryFile.h"
#include "phrasecore/LibraryMerge.h"

#include <string>
#include <vector>

// Task 7：导出 / 导入的无损格式与合并语义。
// 全部用合成夹具（假分类、假短语），临时目录落 %TEMP%，绝不碰真机的 phrases.yaml。

namespace {

phrasecore::Library MakeSampleLibrary() {
  phrasecore::Library lib;
  const int64_t parent = lib.AddCategory(L"工作", 0).id;
  const int64_t child = lib.AddCategory(L"子分类", parent).id;
  phrasecore::Phrase& p1 = lib.AddPhrase(L"第一条短语", child);
  p1.code = L"code-one";
  p1.create_time = 1700000000;
  p1.update_time = 1700001111;
  phrasecore::Phrase& p2 = lib.AddPhrase(L"第二条短语", child);
  p2.code = L"code-two";
  p2.create_time = 1700002222;
  p2.update_time = 1700002222;
  lib.AddPhrase(L"顶层短语", 0);
  return lib;
}

}  // namespace

TEST_CASE(library_file_roundtrip_keeps_every_field) {
  const phrasecore::Library source = MakeSampleLibrary();
  std::string bytes;
  CHECK(phrasecore::SerializeLibraryFile(source, &bytes));
  CHECK(!bytes.empty());
  phrasecore::Library parsed;
  std::wstring err;
  CHECK(phrasecore::ParseLibraryBytes(bytes, &parsed, &err));
  CHECK_EQ(parsed.categories.size(), source.categories.size());
  CHECK_EQ(parsed.phrases.size(), source.phrases.size());
  for (size_t i = 0; i < source.categories.size(); ++i) {
    CHECK_EQ(parsed.categories[i].name, source.categories[i].name);
    CHECK_EQ(parsed.categories[i].parent_id, source.categories[i].parent_id);
    CHECK_EQ(parsed.categories[i].sort, source.categories[i].sort);
  }
  for (size_t i = 0; i < source.phrases.size(); ++i) {
    CHECK_EQ(parsed.phrases[i].content, source.phrases[i].content);
    CHECK_EQ(parsed.phrases[i].code, source.phrases[i].code);
    CHECK_EQ(parsed.phrases[i].category_id, source.phrases[i].category_id);
    CHECK_EQ(parsed.phrases[i].sort, source.phrases[i].sort);
    CHECK_EQ(parsed.phrases[i].create_time, source.phrases[i].create_time);
    CHECK_EQ(parsed.phrases[i].update_time, source.phrases[i].update_time);
  }
}

TEST_CASE(library_file_rejects_fluxing_yaml) {
  // Fluxing 兼容文件没有 version 字段 ⇒ 必须被拒，不能当短语库导进来。
  const std::string fluxing = "- category: \"greet\"\n  text: \"hello\"\n";
  phrasecore::Library lib;
  std::wstring err;
  CHECK(!phrasecore::ParseLibraryBytes(fluxing, &lib, &err));
  CHECK(!err.empty());
}

TEST_CASE(library_file_rejects_broken_yaml) {
  phrasecore::Library lib;
  std::wstring err;
  CHECK(!phrasecore::ParseLibraryBytes("categories: [\n  - id: 1\n", &lib, &err));
  CHECK(!err.empty());
}

TEST_CASE(merge_into_empty_library_restores_ids_verbatim) {
  const phrasecore::Library source = MakeSampleLibrary();
  std::string bytes;
  CHECK(phrasecore::SerializeLibraryFile(source, &bytes));
  phrasecore::Library incoming;
  std::wstring err;
  CHECK(phrasecore::ParseLibraryBytes(bytes, &incoming, &err));

  phrasecore::Library target;  // 空库
  phrasecore::LibraryMergeStats stats;
  CHECK(phrasecore::MergeLibrary(&target, incoming, &stats));
  CHECK_EQ(stats.categories_restored, (int)source.categories.size());
  CHECK_EQ(stats.phrases_restored, (int)source.phrases.size());
  CHECK_EQ(target.categories.size(), source.categories.size());
  CHECK_EQ(target.phrases.size(), source.phrases.size());
  for (size_t i = 0; i < source.categories.size(); ++i) {
    CHECK_EQ(target.categories[i].id, source.categories[i].id);
    CHECK_EQ(target.categories[i].name, source.categories[i].name);
    CHECK_EQ(target.categories[i].parent_id, source.categories[i].parent_id);
    CHECK_EQ(target.categories[i].sort, source.categories[i].sort);
  }
  for (size_t i = 0; i < source.phrases.size(); ++i) {
    CHECK_EQ(target.phrases[i].id, source.phrases[i].id);
    CHECK_EQ(target.phrases[i].content, source.phrases[i].content);
    CHECK_EQ(target.phrases[i].code, source.phrases[i].code);
    CHECK_EQ(target.phrases[i].category_id, source.phrases[i].category_id);
    CHECK_EQ(target.phrases[i].sort, source.phrases[i].sort);
  }
}

TEST_CASE(merge_reuses_same_name_category_and_skips_duplicates) {
  phrasecore::Library current;
  const int64_t cat = current.AddCategory(L"工作", 0).id;
  current.AddPhrase(L"重复内容", cat);
  phrasecore::Library incoming;
  const int64_t incat = incoming.AddCategory(L"工作", 0).id;
  incoming.AddPhrase(L"重复内容", incat);
  incoming.AddPhrase(L"新内容", incat);

  phrasecore::LibraryMergeStats stats;
  CHECK(phrasecore::MergeLibrary(&current, incoming, &stats));
  CHECK_EQ(stats.categories_reused, 1);
  CHECK_EQ(stats.categories_added, 0);
  CHECK_EQ(stats.phrases_skipped_duplicate, 1);
  CHECK_EQ(stats.phrases_added, 1);
  CHECK_EQ(current.categories.size(), (size_t)1);
  CHECK_EQ(current.phrases.size(), (size_t)2);
}

TEST_CASE(merge_keeps_source_order_and_appends_after_existing) {
  phrasecore::Library current;
  const int64_t cat = current.AddCategory(L"工作", 0).id;
  current.AddPhrase(L"原有", cat);
  phrasecore::Library incoming;
  const int64_t incat = incoming.AddCategory(L"工作", 0).id;
  incoming.AddPhrase(L"导入甲", incat);
  incoming.AddPhrase(L"导入乙", incat);

  phrasecore::LibraryMergeStats stats;
  CHECK(phrasecore::MergeLibrary(&current, incoming, &stats));
  CHECK_EQ(stats.phrases_added, 2);
  CHECK_EQ(current.phrases.size(), (size_t)3);
  CHECK_EQ(current.phrases[0].content, L"原有");
  CHECK_EQ(current.phrases[1].content, L"导入甲");
  CHECK_EQ(current.phrases[2].content, L"导入乙");
  CHECK(current.phrases[1].sort > current.phrases[0].sort);
  CHECK(current.phrases[2].sort > current.phrases[1].sort);
}

TEST_CASE(merge_creates_child_category_under_reused_parent) {
  phrasecore::Library current;
  current.AddCategory(L"工作", 0);
  const phrasecore::Library incoming = MakeSampleLibrary();
  phrasecore::LibraryMergeStats stats;
  CHECK(phrasecore::MergeLibrary(&current, incoming, &stats));
  CHECK_EQ(stats.categories_reused, 1);
  CHECK_EQ(stats.categories_added, 1);
  CHECK_EQ(current.categories.size(), (size_t)2);
  // 子分类的父级必须指向被复用的那个分类
  const phrasecore::Category* child = nullptr;
  const phrasecore::Category* parent = nullptr;
  for (const auto& c : current.categories) {
    if (c.name == L"子分类") child = &c;
    if (c.name == L"工作") parent = &c;
  }
  CHECK(child != nullptr);
  CHECK(parent != nullptr);
  if (child != nullptr && parent != nullptr) CHECK_EQ(child->parent_id, parent->id);
}

TEST_CASE(export_library_to_file_writes_lossless_file_and_backs_up_old_target) {
  const phrasecore::Library lib = MakeSampleLibrary();
  const std::wstring dir = testutil::MakeTempDir(L"library-export");
  const std::wstring target = dir + L"\\library.yaml";
  CHECK(testutil::WriteFileBytes(target, "old-target"));
  fluxmanager::LibraryExportSummary sum;
  std::wstring err;
  CHECK(fluxmanager::ExportLibraryToFile(lib, target, true, &sum, &err));
  CHECK_EQ(sum.phrases, (int)lib.phrases.size());
  CHECK_EQ(sum.categories, (int)lib.categories.size());
  CHECK(!sum.backup_path.empty());
  CHECK_EQ(testutil::CountFilesMatching(dir, L"*.bak-*"), 1);
  CHECK_EQ(testutil::FindFileBytes(dir, L"*.bak-*"), std::string("old-target"));
  phrasecore::Library back;
  CHECK(phrasecore::ParseLibraryFile(target, &back, &err));
  CHECK_EQ(back.phrases.size(), lib.phrases.size());
  CHECK_EQ(back.categories.size(), lib.categories.size());
  CHECK(testutil::RemoveTree(dir));
}

TEST_CASE(export_library_failure_keeps_old_bytes_and_cleans_temp) {
  const phrasecore::Library lib = MakeSampleLibrary();
  const std::wstring dir = testutil::MakeTempDir(L"library-export-fail");
  const std::wstring target = dir + L"\\library.yaml";
  CHECK(testutil::WriteFileBytes(target, "old-target"));
  // 持柄无 FILE_SHARE_DELETE ⇒ 原子替换必败。
  HANDLE held = CreateFileW(target.c_str(), GENERIC_READ,
                            FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                            OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
  CHECK(held != INVALID_HANDLE_VALUE);
  fluxmanager::LibraryExportSummary sum;
  std::wstring err;
  CHECK(!fluxmanager::ExportLibraryToFile(lib, target, false, &sum, &err));
  CHECK(!err.empty());
  CHECK_EQ(testutil::ReadFileBytes(target), std::string("old-target"));
  CHECK_EQ(testutil::CountFilesMatching(dir, L"*.tmp-*"), 0);
  if (held != INVALID_HANDLE_VALUE) CloseHandle(held);
  CHECK(testutil::RemoveTree(dir));
}

TEST_CASE(session_import_applies_and_persists_to_disk) {
  phrasecore::Library current;
  current.AddCategory(L"工作", 0);
  current.AddPhrase(L"原有", 0);
  const std::wstring dir = testutil::MakeTempDir(L"session-import");
  const std::wstring path = dir + L"\\phrases.yaml";
  fluxmanager::Session session(current, path);
  phrasecore::Library incoming;
  incoming.AddPhrase(L"导入的", 0);
  phrasecore::LibraryMergeStats stats;
  CHECK(session.ImportLibrary(incoming, &stats));
  CHECK_EQ(stats.phrases_added, 1);
  CHECK_EQ(session.library().phrases.size(), (size_t)2);
  phrasecore::Library back;
  CHECK(phrasecore::LoadLibrary(path, back));
  CHECK_EQ(back.phrases.size(), (size_t)2);
  CHECK(testutil::RemoveTree(dir));
}

TEST_CASE(session_import_keeps_library_when_save_fails) {
  phrasecore::Library current;
  current.AddPhrase(L"原有", 0);
  fluxmanager::Session session(current, L"");
  session.SetSaveFn([](const phrasecore::Library&, std::wstring* err) {
    if (err != nullptr) *err = L"injected save failure";
    return false;
  });
  phrasecore::Library incoming;
  incoming.AddPhrase(L"导入的", 0);
  phrasecore::LibraryMergeStats stats;
  CHECK(!session.ImportLibrary(incoming, &stats));
  CHECK_EQ(session.library().phrases.size(), (size_t)1);
  CHECK_EQ(session.library().phrases[0].content, L"原有");
  CHECK(!session.last_error().empty());
}

TEST_CASE(preview_library_import_does_not_touch_current_library) {
  phrasecore::Library current;
  current.AddCategory(L"工作", 0);
  current.AddPhrase(L"原有", 0);
  phrasecore::Library incoming;
  incoming.AddCategory(L"外部", 0);
  incoming.AddPhrase(L"外部的", 0);

  fluxmanager::LibraryImportPreview preview;
  std::wstring err;
  CHECK(fluxmanager::PreviewLibraryImport(current, incoming, &preview, &err));
  CHECK(err.empty());
  // 预演只在副本上做：current 原封不动。
  CHECK_EQ(current.phrases.size(), (size_t)1);
  CHECK_EQ(current.categories.size(), (size_t)1);
  // 合并后的候选库比现状多一条短语、一个分类。
  CHECK_EQ(preview.candidate.phrases.size(), (size_t)2);
  CHECK_EQ(preview.candidate.categories.size(), (size_t)2);
  CHECK_EQ(preview.stats.phrases_added, 1);
  CHECK_EQ(preview.stats.categories_added, 1);
  CHECK(!preview.restored);
}

TEST_CASE(preview_library_import_into_empty_library_reports_restore) {
  phrasecore::Library current;  // 空库
  phrasecore::Library incoming;
  const int64_t cat = incoming.AddCategory(L"分类", 0).id;
  incoming.AddPhrase(L"短语", cat);

  fluxmanager::LibraryImportPreview preview;
  std::wstring err;
  CHECK(fluxmanager::PreviewLibraryImport(current, incoming, &preview, &err));
  CHECK(preview.restored);
  CHECK_EQ(preview.stats.categories_restored, 1);
  CHECK_EQ(preview.stats.phrases_restored, 1);
  // 原样恢复：连 id 一起还原。
  CHECK_EQ(preview.candidate.categories[0].id, cat);
}

TEST_CASE(same_file_path_normalizes_and_ignores_case) {
  CHECK(fluxmanager::SameFilePath(L"C:\\tmp\\lib.yaml", L"c:\\TMP\\LIB.YAML"));
  CHECK(!fluxmanager::SameFilePath(L"C:\\tmp\\lib.yaml", L"C:\\tmp\\other.yaml"));
  CHECK(!fluxmanager::SameFilePath(L"", L"C:\\tmp\\lib.yaml"));
}
