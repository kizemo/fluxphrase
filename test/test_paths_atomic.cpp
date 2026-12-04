#include "harness.h"
#include "testutil.h"
#include <windows.h>
#include <string>

#include "fluxmanager/AtomicFile.h"
#include "fluxmanager/Paths.h"
#include "phrasecore/Model.h"

TEST_CASE(paths_phrases_beside_config) {
  CHECK(fluxmanager::PhrasesPathFor(L"C:\\a\\b\\config.yaml") == L"C:\\a\\b\\phrases.yaml");
  CHECK(fluxmanager::PhrasesPathFor(L"D:/data/config.yaml") == L"D:/data/phrases.yaml");
  CHECK(fluxmanager::PhrasesPathFor(L"config.yaml") == L"phrases.yaml");
  CHECK(fluxmanager::JoinPath(L"C:\\a", L"config.yaml") == L"C:\\a\\config.yaml");
  CHECK(fluxmanager::JoinPath(L"C:\\a\\", L"config.yaml") == L"C:\\a\\config.yaml");
}

TEST_CASE(atomic_write_replaces_bytes_and_leaves_no_temp) {
  const std::wstring dir = testutil::MakeTempDir(L"fp-atomic");
  const std::wstring path = fluxmanager::JoinPath(dir, L"config.yaml");
  CHECK(testutil::WriteFileBytes(path, "old-bytes"));
  std::wstring err;
  CHECK(fluxmanager::WriteFileAtomic(path, "new-bytes", &err));
  CHECK(testutil::ReadFileBytes(path) == "new-bytes");
  CHECK_EQ(testutil::CountFilesMatching(dir, L"*.tmp-*"), 0);
  testutil::RemoveTree(dir);
}

TEST_CASE(atomic_write_failure_keeps_old_bytes) {
  const std::wstring dir = testutil::MakeTempDir(L"fp-atomic-fail");
  const std::wstring path = fluxmanager::JoinPath(dir, L"config.yaml");
  CHECK(testutil::WriteFileBytes(path, "keep-me"));
  // 鉴别力来源：持柄打开目标文件，允许读、允许写，但**不允许删除/替换**
  //（无 FILE_SHARE_DELETE）。于是 MoveFileExW(REPLACE_EXISTING) 必然失败
  //（共享冲突），而直接截断写仍能成功。
  HANDLE held = CreateFileW(path.c_str(), GENERIC_READ,
                            FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                            OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
  CHECK(held != INVALID_HANDLE_VALUE);
  std::wstring err;
  CHECK(!fluxmanager::WriteFileAtomic(path, "new", &err));
  CHECK(!err.empty());
  CHECK(testutil::ReadFileBytes(path) == "keep-me");
  CHECK_EQ(testutil::CountFilesMatching(dir, L"*.tmp-*"), 0);
  if (held != INVALID_HANDLE_VALUE) CloseHandle(held);
  testutil::RemoveTree(dir);
}

TEST_CASE(atomic_write_creates_file_when_target_absent) {
  const std::wstring dir = testutil::MakeTempDir(L"fp-atomic-new");
  const std::wstring path = fluxmanager::JoinPath(dir, L"fresh.yaml");
  CHECK(!testutil::FileExists(path));
  std::wstring err;
  CHECK(fluxmanager::WriteFileAtomic(path, "hello", &err));
  CHECK(testutil::FileExists(path));
  CHECK(testutil::ReadFileBytes(path) == "hello");
  CHECK_EQ(testutil::CountFilesMatching(dir, L"*.tmp-*"), 0);
  testutil::RemoveTree(dir);
}

TEST_CASE(atomic_write_overwrites_longer_existing_content) {
  const std::wstring dir = testutil::MakeTempDir(L"fp-atomic-short");
  const std::wstring path = fluxmanager::JoinPath(dir, L"config.yaml");
  CHECK(testutil::WriteFileBytes(path, "a-much-longer-old-content"));
  std::wstring err;
  CHECK(fluxmanager::WriteFileAtomic(path, "short", &err));
  const std::string bytes = testutil::ReadFileBytes(path);
  CHECK(bytes == "short");           // 尾部无残留（不是只覆盖前 N 字节）
  CHECK_EQ(bytes.size(), (size_t)5);
  CHECK_EQ(testutil::CountFilesMatching(dir, L"*.tmp-*"), 0);
  testutil::RemoveTree(dir);
}

TEST_CASE(atomic_write_rejects_empty_path) {
  const std::wstring dir = testutil::MakeTempDir(L"fp-atomic-empty");
  const int dir_files_before = testutil::CountFilesMatching(dir, L"*");
  const int cwd_tmp_before = testutil::CountFilesMatching(L".", L"*.tmp-*");
  std::wstring err;
  CHECK(!fluxmanager::WriteFileAtomic(L"", "x", &err));
  CHECK(!err.empty());
  CHECK_EQ(testutil::CountFilesMatching(dir, L"*"), dir_files_before);
  CHECK_EQ(testutil::CountFilesMatching(L".", L"*.tmp-*"), cwd_tmp_before);
  testutil::RemoveTree(dir);
}

TEST_CASE(save_library_atomic_roundtrips_through_load) {
  const std::wstring dir = testutil::MakeTempDir(L"fp-save-rt");
  const std::wstring path = fluxmanager::JoinPath(dir, L"library.yaml");
  phrasecore::Library lib;
  const int64_t cat = lib.AddCategory(L"问候", 0).id;
  phrasecore::Phrase& phrase = lib.AddPhrase(L"你好", cat);
  phrase.code = L"nihao";
  phrase.sort = 7;
  std::wstring err;
  CHECK(fluxmanager::SaveLibraryAtomic(path, lib, &err));
  const std::string raw = testutil::ReadFileBytes(path);
  CHECK(raw.rfind("version: 1", 0) == 0);         // YAML 头
  CHECK(raw.compare(0, 3, "\xEF\xBB\xBF") != 0);  // UTF-8 无 BOM
  phrasecore::Library loaded;
  CHECK(phrasecore::LoadLibrary(path, loaded));
  CHECK_EQ(loaded.categories.size(), (size_t)1);
  CHECK_EQ(loaded.phrases.size(), (size_t)1);
  if (!loaded.categories.empty()) {
    CHECK_EQ(loaded.categories[0].id, cat);
    CHECK(loaded.categories[0].name == L"问候");
  }
  if (!loaded.phrases.empty()) {
    CHECK(loaded.phrases[0].content == L"你好");
    CHECK(loaded.phrases[0].code == L"nihao");
    CHECK_EQ(loaded.phrases[0].category_id, cat);
    CHECK_EQ(loaded.phrases[0].sort, 7);
  }
  testutil::RemoveTree(dir);
}

TEST_CASE(save_library_atomic_overwrites_existing_file) {
  const std::wstring dir = testutil::MakeTempDir(L"fp-save-over");
  const std::wstring path = fluxmanager::JoinPath(dir, L"library.yaml");
  phrasecore::Library old_lib;
  old_lib.AddPhrase(L"old-content", 0);
  CHECK(phrasecore::SaveLibrary(path, old_lib));
  phrasecore::Library lib;
  lib.AddPhrase(L"new-content", 0);
  std::wstring err;
  CHECK(fluxmanager::SaveLibraryAtomic(path, lib, &err));
  phrasecore::Library loaded;
  CHECK(phrasecore::LoadLibrary(path, loaded));
  CHECK_EQ(loaded.phrases.size(), (size_t)1);
  if (!loaded.phrases.empty()) CHECK(loaded.phrases[0].content == L"new-content");
  CHECK_EQ(testutil::CountFilesMatching(dir, L"*.tmp-*"), 0);
  testutil::RemoveTree(dir);
}

TEST_CASE(backup_file_copies_original_bytes) {
  const std::wstring dir = testutil::MakeTempDir(L"fp-backup");
  const std::wstring path = fluxmanager::JoinPath(dir, L"config.yaml");
  CHECK(testutil::WriteFileBytes(path, "payload"));
  std::wstring err;
  const std::wstring backup = fluxmanager::BackupFile(path, &err);
  CHECK(!backup.empty());
  CHECK(err.empty());
  CHECK(testutil::ReadFileBytes(path) == "payload");
  CHECK(testutil::ReadFileBytes(backup) == "payload");
  CHECK_EQ(testutil::CountFilesMatching(dir, L"*.bak-*"), 1);
  testutil::RemoveTree(dir);
}

TEST_CASE(backup_file_repeat_appends_dash_one) {
  const std::wstring dir = testutil::MakeTempDir(L"fp-backup2");
  const std::wstring path = fluxmanager::JoinPath(dir, L"config.yaml");
  CHECK(testutil::WriteFileBytes(path, "payload"));
  std::wstring err;
  const std::wstring first = fluxmanager::BackupFile(path, &err);
  const std::wstring second = fluxmanager::BackupFile(path, &err);
  CHECK(!first.empty());
  CHECK(!second.empty());
  CHECK(first != second);                            // 两个不同的备份文件
  CHECK(testutil::ReadFileBytes(first) == "payload"); // 第一个未被覆盖
  CHECK(testutil::ReadFileBytes(second) == "payload");
  CHECK_EQ(testutil::CountFilesMatching(dir, L"*.bak-*"), 2);
  // 重名后缀契约：base + ".bak-" + yyyyMMdd-HHmmss（15 位），冲突再追加 "-1"
  const std::wstring s0 = fluxmanager::TimestampSuffix(path, 0);
  const std::wstring s1 = fluxmanager::TimestampSuffix(path, 1);
  CHECK(s0.rfind(path + L".bak-", 0) == 0);
  CHECK_EQ(s0.size(), path.size() + 5 + 15);
  CHECK(s1.rfind(path + L".bak-", 0) == 0);
  CHECK_EQ(s1.size(), s0.size() + 2);
  CHECK(s1.substr(s1.size() - 2) == L"-1");
  testutil::RemoveTree(dir);
}
