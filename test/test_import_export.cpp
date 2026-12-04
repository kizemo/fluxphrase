#include "harness.h"
#include "testutil.h"
#include "fluxmanager/ImportExport.h"
#include "fluxmanager/AtomicFile.h"
#include "phrasecore/Converter.h"
#include "phrasecore/FluxingCodec.h"
#include <string>
#include <vector>

// Task 3: ImportExport 预演 / 损失统计 / 目标备份。
// 临时目录全部落 %TEMP%（testutil::MakeTempDir），绝不触碰 %APPDATA%。

TEST_CASE(import_preview_counts_without_mutation) {
  phrasecore::Library current;
  std::vector<phrasecore::FluxingPhrase> incoming = {
      {L"你好", L"问候"}, {L"", L"问候"}, {L"你好", L"问候"}, {L"再见", L""}};
  fluxmanager::ImportPreview pv;
  std::wstring err;
  CHECK(fluxmanager::PreviewImport(current, incoming, &pv, &err));
  CHECK_EQ(pv.summary.imported, 2);
  CHECK_EQ(pv.summary.skipped_empty, 1);
  CHECK_EQ(pv.summary.skipped_duplicate, 1);
  CHECK_EQ(pv.summary.categories_created, 1);
  CHECK_EQ(pv.candidate.phrases.size(), (size_t)2);
  CHECK_EQ(pv.incoming.size(), (size_t)4);
  // current 绝不动
  CHECK_EQ(current.phrases.size(), (size_t)0);
  CHECK_EQ(current.categories.size(), (size_t)0);
}

TEST_CASE(import_preview_reuses_existing_category) {
  phrasecore::Library current;
  current.AddCategory(L"问候", 0);
  std::vector<phrasecore::FluxingPhrase> incoming = {{L"你好", L"问候"}};
  fluxmanager::ImportPreview pv;
  std::wstring err;
  CHECK(fluxmanager::PreviewImport(current, incoming, &pv, &err));
  CHECK_EQ(pv.summary.imported, 1);
  CHECK_EQ(pv.summary.categories_created, 0);
  CHECK_EQ(pv.candidate.categories.size(), (size_t)1);
}

TEST_CASE(import_preview_empty_category_maps_to_default) {
  phrasecore::Library current;
  std::vector<phrasecore::FluxingPhrase> incoming = {{L"谢谢", L""}};
  fluxmanager::ImportPreview pv;
  std::wstring err;
  CHECK(fluxmanager::PreviewImport(current, incoming, &pv, &err));
  CHECK_EQ(pv.summary.imported, 1);
  CHECK_EQ(pv.summary.categories_created, 0);
  CHECK_EQ(pv.candidate.phrases.size(), (size_t)1);
  CHECK_EQ(pv.candidate.phrases[0].category_id, (int64_t)0);
  CHECK_EQ(pv.candidate.categories.size(), (size_t)0);
}

TEST_CASE(import_preview_candidate_includes_current_library) {
  phrasecore::Library current;
  current.AddPhrase(L"旧短语", 0);
  std::vector<phrasecore::FluxingPhrase> incoming = {{L"新短语", L""}};
  fluxmanager::ImportPreview pv;
  std::wstring err;
  CHECK(fluxmanager::PreviewImport(current, incoming, &pv, &err));
  CHECK_EQ(pv.summary.imported, 1);
  CHECK_EQ(pv.candidate.phrases.size(), (size_t)2);
  CHECK_EQ(current.phrases.size(), (size_t)1);
}

TEST_CASE(export_reports_losses_and_roundtrips) {
  phrasecore::Library lib;
  int64_t parent_id = lib.AddCategory(L"父", 0).id;
  int64_t child_id = lib.AddCategory(L"子", parent_id).id;
  phrasecore::Phrase& p = lib.AddPhrase(L"你好", child_id);
  p.code = L"nihao";
  lib.AddPhrase(L"", child_id);
  std::wstring dir = testutil::MakeTempDir(L"export-loss");
  std::wstring target = dir + L"\\out.yaml";
  fluxmanager::ExportSummary sum;
  std::wstring err;
  CHECK(fluxmanager::ExportToFile(lib, target, false, &sum, &err));
  CHECK_EQ(sum.exported, 1);
  CHECK_EQ(sum.skipped_empty, 1);
  CHECK_EQ(sum.dropped_code, 1);
  CHECK(sum.hierarchy_dropped);
  // 往返走 LoadFluxingYaml（导出格式带 BOM+CRLF，是 Fluxing 兼容格式）
  std::vector<phrasecore::FluxingPhrase> back;
  CHECK(phrasecore::LoadFluxingYaml(target, back));
  CHECK_EQ(back.size(), (size_t)1);
  CHECK_EQ(back[0].text, L"你好");
  CHECK_EQ(back[0].category, L"子");
  CHECK(testutil::RemoveTree(dir));
}

TEST_CASE(export_backup_keeps_original_bytes) {
  phrasecore::Library lib;
  lib.AddPhrase(L"新内容", 0);
  std::wstring dir = testutil::MakeTempDir(L"export-backup");
  std::wstring target = dir + L"\\target.yaml";
  CHECK(testutil::WriteFileBytes(target, "old-target"));
  fluxmanager::ExportSummary sum;
  std::wstring err;
  CHECK(fluxmanager::ExportToFile(lib, target, true, &sum, &err));
  CHECK_EQ(testutil::CountFilesMatching(dir, L"*.bak-*"), 1);
  CHECK_EQ(testutil::FindFileBytes(dir, L"*.bak-*"), std::string("old-target"));
  CHECK(testutil::ReadFileBytes(target) != std::string("old-target"));
  CHECK(testutil::RemoveTree(dir));
}

TEST_CASE(export_no_backup_when_flag_false) {
  phrasecore::Library lib;
  lib.AddPhrase(L"新内容", 0);
  std::wstring dir = testutil::MakeTempDir(L"export-nobackup");
  std::wstring target = dir + L"\\target.yaml";
  CHECK(testutil::WriteFileBytes(target, "old-target"));
  fluxmanager::ExportSummary sum;
  std::wstring err;
  CHECK(fluxmanager::ExportToFile(lib, target, false, &sum, &err));
  CHECK_EQ(testutil::CountFilesMatching(dir, L"*.bak-*"), 0);
  CHECK(testutil::ReadFileBytes(target) != std::string("old-target"));
  std::vector<phrasecore::FluxingPhrase> back;
  CHECK(phrasecore::LoadFluxingYaml(target, back));
  CHECK_EQ(back.size(), (size_t)1);
  CHECK_EQ(back[0].text, L"新内容");
  CHECK(testutil::RemoveTree(dir));
}

TEST_CASE(export_backup_collision_appends_dash_one) {
  // review-task2 Minor-2 消化：直接断言真实备份名 "-1" 冲突后缀。
  // 防跨秒：若 ExportToFile 跨秒，备份名与预置名不冲突 ⇒ 换全新目录重试。
  phrasecore::Library lib;
  lib.AddPhrase(L"新内容", 0);
  bool hit = false;
  for (int attempt = 0; attempt < 8 && !hit; ++attempt) {
    std::wstring dir = testutil::MakeTempDir(L"export-collision");
    std::wstring target = dir + L"\\target.yaml";
    CHECK(testutil::WriteFileBytes(target, "old-target"));
    // TimestampSuffix 返回完整路径（AtomicFile.cpp:140）
    std::wstring first = fluxmanager::TimestampSuffix(target, 0);
    CHECK(testutil::WriteFileBytes(first, "occupied"));
    fluxmanager::ExportSummary sum;
    std::wstring err;
    CHECK(fluxmanager::ExportToFile(lib, target, true, &sum, &err));
    std::wstring second = first + L"-1";
    if (testutil::FileExists(second)) {
      CHECK_EQ(testutil::ReadFileBytes(second), std::string("old-target"));
      CHECK_EQ(testutil::ReadFileBytes(first), std::string("occupied"));
      CHECK_EQ(testutil::CountFilesMatching(dir, L"*.bak-*"), 2);
      hit = true;
    }
    CHECK(testutil::RemoveTree(dir));
  }
  CHECK(hit);
}

TEST_CASE(export_failure_keeps_old_bytes_and_cleans_temp) {
  phrasecore::Library lib;
  lib.AddPhrase(L"新内容", 0);
  std::wstring dir = testutil::MakeTempDir(L"export-fail");
  std::wstring target = dir + L"\\target.yaml";
  CHECK(testutil::WriteFileBytes(target, "old-target"));
  // 持柄无 FILE_SHARE_DELETE：MoveFileExW 替换必败，而 ofstream 直写可成
  //（判别「绕过原子替换直接写目标」的变异体）。
  HANDLE held = CreateFileW(target.c_str(), GENERIC_READ,
                            FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                            OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
  CHECK(held != INVALID_HANDLE_VALUE);
  fluxmanager::ExportSummary sum;
  std::wstring err;
  CHECK(!fluxmanager::ExportToFile(lib, target, false, &sum, &err));
  CHECK(!err.empty());
  // 统计先于 I/O：即使失败，sum 也已给出
  CHECK_EQ(sum.exported, 1);
  CHECK_EQ(testutil::ReadFileBytes(target), std::string("old-target"));
  CHECK_EQ(testutil::CountFilesMatching(dir, L"*.tmp-export"), 0);
  if (held != INVALID_HANDLE_VALUE) CloseHandle(held);
  CHECK(testutil::RemoveTree(dir));
}

TEST_CASE(export_empty_library_writes_valid_empty_yaml) {
  phrasecore::Library lib;
  std::wstring dir = testutil::MakeTempDir(L"export-empty");
  std::wstring target = dir + L"\\empty.yaml";
  fluxmanager::ExportSummary sum;
  std::wstring err;
  CHECK(fluxmanager::ExportToFile(lib, target, false, &sum, &err));
  CHECK_EQ(sum.exported, 0);
  CHECK_EQ(sum.skipped_empty, 0);
  CHECK_EQ(sum.dropped_code, 0);
  CHECK(!sum.hierarchy_dropped);
  std::vector<phrasecore::FluxingPhrase> back;
  CHECK(phrasecore::LoadFluxingYaml(target, back));
  CHECK_EQ(back.size(), (size_t)0);
  CHECK(testutil::RemoveTree(dir));
}
