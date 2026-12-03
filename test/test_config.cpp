#include "harness.h"
#include "testutil.h"
#include "fluxconfig/Config.h"
#include <cstdio>
#include <cstring>
#include <string>

using fluxphrase::config::Config;
using fluxphrase::config::LogLevel;

namespace {

// 临时文件放在 %TEMP%，不依赖夹具目录存在，也不碰用户真实的
// %APPDATA%\FluxPhrase\config.yaml 与 %APPDATA%\Fluxing\phrases.yaml。
std::wstring TempPath(const wchar_t* name) {
  wchar_t buf[MAX_PATH];
  DWORD n = GetTempPathW(MAX_PATH, buf);
  if (n == 0 || n >= MAX_PATH) return std::wstring();
  return std::wstring(buf, n) + L"fluxphrase-m1-" + name;
}

std::wstring TempDirOf(const std::wstring& path) {
  const size_t pos = path.find_last_of(L'\\');
  return pos == std::wstring::npos ? std::wstring() : path.substr(0, pos + 1);
}

// 写临时文件；写失败直接判红，不静默跳过。
bool WriteTempBytes(const std::wstring& path, const char* bytes, size_t len) {
  FILE* f = nullptr;
  if (_wfopen_s(&f, path.c_str(), L"wb") != 0 || f == nullptr) return false;
  const size_t written = fwrite(bytes, 1, len, f);
  fclose(f);
  return written == len;
}

void RemoveTemp(const std::wstring& path) { DeleteFileW(path.c_str()); }

// 找 <path>.corrupt-* 备份文件；返回第一个的完整路径，没有则返回空串。
std::wstring FindCorruptBackup(const std::wstring& path) {
  WIN32_FIND_DATAW fd;
  HANDLE h = FindFirstFileW((path + L".corrupt-*").c_str(), &fd);
  if (h == INVALID_HANDLE_VALUE) return std::wstring();
  const std::wstring found = TempDirOf(path) + fd.cFileName;
  FindClose(h);
  return found;
}

}  // namespace

TEST_CASE(config_defaults_when_file_absent) {
  Config cfg;
  std::wstring p = TempPath(L"absent.yaml");
  CHECK(!p.empty());  // 前置：%TEMP% 可用
  if (p.empty()) return;
  RemoveTemp(p);  // 前置：确保文件确实不存在
  CHECK(!fluxphrase::config::LoadConfig(p, cfg));
  CHECK_EQ((int)cfg.log_level, (int)LogLevel::kError);
  CHECK_EQ(cfg.version, 1);
  CHECK(cfg.hotkey == L"Alt+.");
  CHECK(cfg.inject_mode == L"clipboard");
  CHECK_EQ(cfg.panel_x, -1);
  CHECK_EQ(cfg.panel_y, -1);
  CHECK(FindCorruptBackup(p).empty());  // 缺文件不产生备份
}

TEST_CASE(config_roundtrip_preserves_fields) {
  Config in;
  in.log_level = LogLevel::kDebug;
  in.hotkey = L"Alt+/";
  in.inject_mode = L"sendinput";
  in.panel_x = 120;
  in.panel_y = 340;
  std::wstring p = TempPath(L"roundtrip.yaml");
  CHECK(!p.empty());
  if (p.empty()) return;
  RemoveTemp(p);
  CHECK(fluxphrase::config::SaveConfig(p, in));
  Config out;
  CHECK(fluxphrase::config::LoadConfig(p, out));
  CHECK_EQ((int)out.log_level, (int)LogLevel::kDebug);
  CHECK(out.hotkey == in.hotkey);
  CHECK(out.inject_mode == in.inject_mode);
  CHECK_EQ(out.panel_x, 120);
  CHECK_EQ(out.panel_y, 340);
  CHECK_EQ(out.version, 1);
  // 读回通过不代表键名对得上外部约定：直接查落盘的 schema 键。
  const std::string bytes = testutil::ReadFileBytes(p);
  CHECK(bytes.find("version: 1") != std::string::npos);
  CHECK(bytes.find("log_level: debug") != std::string::npos);
  CHECK(bytes.find("hotkey:") != std::string::npos);
  CHECK(bytes.find("Alt+/") != std::string::npos);
  CHECK(bytes.find("inject_mode: sendinput") != std::string::npos);
  CHECK(bytes.find("panel_x: 120") != std::string::npos);
  CHECK(bytes.find("panel_y: 340") != std::string::npos);
  CHECK(bytes.size() >= 3);
  if (bytes.size() >= 3) {  // 无 BOM（守卫后再索引）
    CHECK(!((unsigned char)bytes[0] == 0xEF && (unsigned char)bytes[1] == 0xBB &&
            (unsigned char)bytes[2] == 0xBF));
  }
  RemoveTemp(p);
}

TEST_CASE(config_invalid_log_level_falls_back_to_default) {
  std::wstring p = TempPath(L"badlevel.yaml");
  CHECK(!p.empty());
  if (p.empty()) return;
  RemoveTemp(p);
  const char* s = "version: 1\nlog_level: verbose\n";
  CHECK(WriteTempBytes(p, s, strlen(s)));
  Config cfg;
  CHECK(fluxphrase::config::LoadConfig(p, cfg));
  CHECK_EQ((int)cfg.log_level, (int)LogLevel::kError);  // 非法值回落默认，不崩
  CHECK_EQ(cfg.version, 1);
  CHECK(cfg.hotkey == L"Alt+.");  // 没写的字段保持默认
  CHECK(cfg.inject_mode == L"clipboard");
  // ParseLogLevel 契约：非法值 ok=false；大小写不敏感。
  bool ok = true;
  CHECK_EQ((int)fluxphrase::config::ParseLogLevel(L"verbose", &ok),
           (int)LogLevel::kError);
  CHECK(!ok);
  ok = false;
  CHECK_EQ((int)fluxphrase::config::ParseLogLevel(L"WARN", &ok), (int)LogLevel::kWarn);
  CHECK(ok);
  ok = false;
  CHECK_EQ((int)fluxphrase::config::ParseLogLevel(L"Debug", &ok),
           (int)LogLevel::kDebug);
  CHECK(ok);
  CHECK(std::wstring(fluxphrase::config::LogLevelName(LogLevel::kWarn)) == L"warn");
  CHECK(std::wstring(fluxphrase::config::LogLevelName(LogLevel::kError)) == L"error");
  RemoveTemp(p);
}

TEST_CASE(config_corrupt_file_returns_false_and_defaults) {
  std::wstring p = TempPath(L"corrupt.yaml");
  CHECK(!p.empty());
  if (p.empty()) return;
  RemoveTemp(p);
  // 任务书样本用 strlen() 写盘，会在内嵌 NUL 处截断，坏字节根本没落盘；
  // 这里按 sizeof(s)-1 写全，保留 NUL/0x01 这些真正的坏字节。
  const char* s = "\t: : [broken\n\x00\x01";
  CHECK(WriteTempBytes(p, s, sizeof(s) - 1));
  Config cfg;
  CHECK(!fluxphrase::config::LoadConfig(p, cfg));
  CHECK_EQ((int)cfg.log_level, (int)LogLevel::kError);
  CHECK_EQ(cfg.version, 1);
  CHECK(cfg.hotkey == L"Alt+.");
  CHECK(cfg.inject_mode == L"clipboard");
  CHECK_EQ(cfg.panel_x, -1);
  CHECK_EQ(cfg.panel_y, -1);

  // 备份并写默认：损坏文件另存 .corrupt-<时间戳>，原路径变成可读的默认配置。
  Config defaults;
  CHECK(fluxphrase::config::BackupAndWriteDefault(p, defaults));
  const std::wstring backup = FindCorruptBackup(p);
  CHECK(!backup.empty());  // 损坏文件确实被另存（不静默丢数据）
  if (!backup.empty()) RemoveTemp(backup);
  Config back;
  CHECK(fluxphrase::config::LoadConfig(p, back));  // 新写的默认配置可读
  CHECK_EQ((int)back.log_level, (int)LogLevel::kError);
  CHECK_EQ(back.version, 1);
  RemoveTemp(p);
}

TEST_CASE(config_unknown_keys_are_ignored) {
  std::wstring p = TempPath(L"unknown.yaml");
  CHECK(!p.empty());
  if (p.empty()) return;
  RemoveTemp(p);
  const char* s = "version: 1\nlog_level: warn\nfuture_key: 42\n";
  CHECK(WriteTempBytes(p, s, strlen(s)));
  Config cfg;
  CHECK(fluxphrase::config::LoadConfig(p, cfg));
  CHECK_EQ((int)cfg.log_level, (int)LogLevel::kWarn);
  CHECK_EQ(cfg.version, 1);
  CHECK(cfg.hotkey == L"Alt+.");  // 未知键不影响其它字段的默认值
  CHECK(cfg.inject_mode == L"clipboard");
  CHECK_EQ(cfg.panel_x, -1);
  CHECK_EQ(cfg.panel_y, -1);
  RemoveTemp(p);
}
