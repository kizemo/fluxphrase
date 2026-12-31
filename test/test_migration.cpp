#include "harness.h"
#include "testutil.h"
#include "fluxmanager/Migration.h"
#include "phrasecore/LibraryFile.h"
#include <string>

// 1.6.0：整机迁移包（短语库 + 设置打包成一个文件，换机一键带走）。
// 临时目录全部落 %TEMP%（testutil::MakeTempDir），绝不触碰 %APPDATA%。

namespace {

// 造一个非空库：一个分类 + 一条带 code 的短语。
phrasecore::Library MakeSampleLibrary() {
  phrasecore::Library lib;
  const int64_t cat_id = lib.AddCategory(L"问候", 0).id;
  phrasecore::Phrase& p = lib.AddPhrase(L"你好", cat_id);
  p.code = L"nihao";
  return lib;
}

std::string LibraryBytesOf(const phrasecore::Library& lib) {
  std::string bytes;
  CHECK(phrasecore::SerializeLibraryFile(lib, &bytes));
  return bytes;
}

}  // namespace

TEST_CASE(migration_base64_roundtrip) {
  const std::string cases[] = {
      std::string(),
      std::string("a"),
      std::string("ab"),
      std::string("abc"),
      std::string("abcd"),
      std::string("\x00\x01\xFF\xFE", 4),
  };
  for (const std::string& raw : cases) {
    const std::string encoded = fluxmanager::Base64Encode(raw);
    CHECK_EQ(encoded.size() % 4, (size_t)0);
    std::string decoded;
    CHECK(fluxmanager::Base64Decode(encoded, &decoded));
    CHECK_EQ(decoded, raw);
  }
}

TEST_CASE(migration_base64_rejects_invalid_input) {
  std::string out;
  // 非法字符
  CHECK(!fluxmanager::Base64Decode("ab*d", &out));
  // 长度不是 4 的倍数
  CHECK(!fluxmanager::Base64Decode("abc", &out));
  // 填充位非零（"QQ==" 的后 4 位必须是 0）
  CHECK(!fluxmanager::Base64Decode("QR==", &out));
  // 填充之后又出现数据
  CHECK(!fluxmanager::Base64Decode("QQ==QQ==", &out));
}

TEST_CASE(migration_package_roundtrip_preserves_bytes) {
  const phrasecore::Library lib = MakeSampleLibrary();
  const std::string lib_bytes = LibraryBytesOf(lib);
  const std::string config_bytes = "version: 1\nhotkey: \"Alt+.\"\n";
  const std::string pkg_bytes =
      fluxmanager::BuildMigrationPackageBytes(lib, config_bytes, L"1.6.0");
  CHECK(!pkg_bytes.empty());

  fluxmanager::MigrationPackage pkg;
  std::wstring err;
  CHECK(fluxmanager::ParseMigrationPackageBytes(pkg_bytes, &pkg, &err));
  CHECK_EQ(pkg.app_version, std::wstring(L"1.6.0"));
  CHECK_EQ(pkg.library_bytes, lib_bytes);
  CHECK_EQ(pkg.config_bytes, config_bytes);

  // 解析出来的库字节仍能还原成同一个库。
  phrasecore::Library back;
  CHECK(phrasecore::ParseLibraryBytes(pkg.library_bytes, &back, &err));
  CHECK_EQ(back.phrases.size(), (size_t)1);
  CHECK_EQ(back.categories.size(), (size_t)1);
  CHECK_EQ(back.phrases[0].content, L"你好");
}

TEST_CASE(migration_package_roundtrip_without_config) {
  const phrasecore::Library lib = MakeSampleLibrary();
  const std::string pkg_bytes = fluxmanager::BuildMigrationPackageBytes(lib, std::string(), L"1.6.0");
  fluxmanager::MigrationPackage pkg;
  std::wstring err;
  CHECK(fluxmanager::ParseMigrationPackageBytes(pkg_bytes, &pkg, &err));
  CHECK(pkg.config_bytes.empty());
  CHECK_EQ(pkg.library_bytes, LibraryBytesOf(lib));
}

TEST_CASE(migration_package_rejects_foreign_file) {
  fluxmanager::MigrationPackage pkg;
  std::wstring err;
  CHECK(!fluxmanager::ParseMigrationPackageBytes("hello world", &pkg, &err));
  CHECK(!err.empty());
}

TEST_CASE(migration_package_rejects_corrupted_payload) {
  const phrasecore::Library lib = MakeSampleLibrary();
  std::string pkg_bytes =
      fluxmanager::BuildMigrationPackageBytes(lib, "cfg", L"1.6.0");
  const std::string marker = "library: ";
  const size_t pos = pkg_bytes.find(marker);
  CHECK(pos != std::string::npos);
  // 把 base64 载荷的第一个字符换成非法字符 ⇒ 解码必失败。
  pkg_bytes[pos + marker.size()] = '@';
  fluxmanager::MigrationPackage pkg;
  std::wstring err;
  CHECK(!fluxmanager::ParseMigrationPackageBytes(pkg_bytes, &pkg, &err));
  CHECK(!err.empty());
}

TEST_CASE(migration_export_writes_parsable_file) {
  const phrasecore::Library lib = MakeSampleLibrary();
  const std::wstring dir = testutil::MakeTempDir(L"migration-export");
  const std::wstring target = dir + L"\\backup.fluxpkg";
  std::wstring err;
  CHECK(fluxmanager::ExportMigrationPackage(lib, "hotkey: \"Alt+.\"\n", L"1.6.0", target, false,
                                           &err));
  CHECK(testutil::FileExists(target));

  fluxmanager::MigrationPackage pkg;
  std::wstring perr;
  CHECK(fluxmanager::ParseMigrationPackageFile(target, &pkg, &perr));
  CHECK_EQ(pkg.app_version, std::wstring(L"1.6.0"));
  CHECK_EQ(pkg.library_bytes, LibraryBytesOf(lib));
  CHECK_EQ(pkg.config_bytes, std::string("hotkey: \"Alt+.\"\n"));
  CHECK(testutil::RemoveTree(dir));
}

TEST_CASE(migration_export_backup_keeps_original_bytes) {
  const phrasecore::Library lib = MakeSampleLibrary();
  const std::wstring dir = testutil::MakeTempDir(L"migration-backup");
  const std::wstring target = dir + L"\\backup.fluxpkg";
  CHECK(testutil::WriteFileBytes(target, "old-target"));
  std::wstring err;
  CHECK(fluxmanager::ExportMigrationPackage(lib, std::string(), L"1.6.0", target, true, &err));
  CHECK_EQ(testutil::CountFilesMatching(dir, L"*.bak-*"), 1);
  CHECK_EQ(testutil::FindFileBytes(dir, L"*.bak-*"), std::string("old-target"));
  CHECK(testutil::ReadFileBytes(target) != std::string("old-target"));
  CHECK(testutil::RemoveTree(dir));
}

TEST_CASE(migration_export_failure_keeps_old_bytes) {
  const phrasecore::Library lib = MakeSampleLibrary();
  const std::wstring dir = testutil::MakeTempDir(L"migration-fail");
  const std::wstring target = dir + L"\\backup.fluxpkg";
  CHECK(testutil::WriteFileBytes(target, "old-target"));
  // 持柄禁止删除/替换：MoveFileExW 替换必败，旧字节必须原样保留。
  HANDLE held = CreateFileW(target.c_str(), GENERIC_READ,
                            FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                            OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
  CHECK(held != INVALID_HANDLE_VALUE);
  std::wstring err;
  CHECK(!fluxmanager::ExportMigrationPackage(lib, std::string(), L"1.6.0", target, false, &err));
  CHECK(!err.empty());
  CHECK_EQ(testutil::ReadFileBytes(target), std::string("old-target"));
  CHECK_EQ(testutil::CountFilesMatching(dir, L"*.tmp-*"), 0);
  if (held != INVALID_HANDLE_VALUE) CloseHandle(held);
  CHECK(testutil::RemoveTree(dir));
}

TEST_CASE(migration_parse_rejects_missing_file) {
  const std::wstring dir = testutil::MakeTempDir(L"migration-missing");
  fluxmanager::MigrationPackage pkg;
  std::wstring err;
  CHECK(!fluxmanager::ParseMigrationPackageFile(dir + L"\\nope.fluxpkg", &pkg, &err));
  CHECK(!err.empty());
  CHECK(testutil::RemoveTree(dir));
}
