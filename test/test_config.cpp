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
  CHECK(cfg.autostart);
  CHECK_EQ(cfg.panel_x, -1);
  CHECK_EQ(cfg.panel_y, -1);
  CHECK(FindCorruptBackup(p).empty());  // 缺文件不产生备份
}

TEST_CASE(config_roundtrip_preserves_fields) {
  Config in;
  in.log_level = LogLevel::kDebug;
  in.hotkey = L"Alt+/";
  in.inject_mode = L"sendinput";
  in.autostart = false;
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
  CHECK(!out.autostart);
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
  CHECK(bytes.find("autostart: false") != std::string::npos);
  CHECK(bytes.find("panel_x: 120") != std::string::npos);
  CHECK(bytes.find("panel_y: 340") != std::string::npos);
  CHECK(bytes.size() >= 3);
  if (bytes.size() >= 3) {  // 无 BOM（守卫后再索引）
    CHECK(!((unsigned char)bytes[0] == 0xEF && (unsigned char)bytes[1] == 0xBB &&
            (unsigned char)bytes[2] == 0xBF));
  }
  RemoveTemp(p);
}

TEST_CASE(config_autostart_parses_bool_and_falls_back) {
  std::wstring p = TempPath(L"autostart.yaml");
  CHECK(!p.empty());
  if (p.empty()) return;
  RemoveTemp(p);
  const char* good = "version: 1\nautostart: false\n";
  CHECK(WriteTempBytes(p, good, strlen(good)));
  Config cfg;
  CHECK(fluxphrase::config::LoadConfig(p, cfg));
  CHECK(!cfg.autostart);
  RemoveTemp(p);
  const char* bad = "version: 1\nautostart: notabool\n";
  CHECK(WriteTempBytes(p, bad, strlen(bad)));
  Config cfg2;
  CHECK(fluxphrase::config::LoadConfig(p, cfg2));
  CHECK(cfg2.autostart);  // 非法值回落默认 true，整体仍加载成功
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
  // 损坏样本：sizeof 必须作用在数组类型上，才是字面量的真实长度。
  // （写成 const char* 时 sizeof 只是指针大小 8，写盘会只剩 7 字节，
  //   NUL/0x01 这些坏字节根本没落盘，样本覆盖反而比任务书的 strlen 更差。）
  // 本文件 15 字节全写：制表符缩进 + 非法 map value + 行尾 NUL + 0x01。
  static constexpr char kCorruptBytes[] = "\t: : [broken\n\x00\x01";
  CHECK(WriteTempBytes(p, kCorruptBytes, sizeof(kCorruptBytes) - 1));
  // 自校验：磁盘上的字节必须逐字节等于样本，否则这个用例会假绿。
  const std::string intended(kCorruptBytes, sizeof(kCorruptBytes) - 1);
  const std::string on_disk = testutil::ReadFileBytes(p);
  CHECK_EQ(intended.size(), (size_t)15);  // 长度写死：样本被截短时不能再自洽
  CHECK(on_disk.size() == 15);
  CHECK(on_disk == intended);
  CHECK(on_disk.find('\0') != std::string::npos);   // NUL 确实落盘
  CHECK(on_disk.find('\x01') != std::string::npos);  // 0x01 确实落盘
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

// 默认路径契约：%APPDATA%\FluxPhrase\config.yaml。
// 只断言函数返回的字符串，不创建/读取真实的 %APPDATA%\FluxPhrase 目录
// （DefaultConfigDir 里的 CSIDL_FLAG_CREATE 只作用于 %APPDATA% 本身，
//   它必然已存在；FluxPhrase 子目录本库从不创建）。
TEST_CASE(config_default_paths_use_appdata_fluxphrase_dir) {
  const std::wstring dir = fluxphrase::config::DefaultConfigDir();
  CHECK(!dir.empty());  // 取不到 %APPDATA% 时直接判红
  if (dir.empty()) return;
  const std::wstring path = fluxphrase::config::DefaultConfigPath();
  CHECK(!path.empty());
  if (path.empty()) return;

  // 目录：以 FluxPhrase 结尾，且不带尾分隔符（与 Config.h:26 的注释一致）。
  CHECK(dir.size() > 10);
  if (dir.size() <= 10) return;
  CHECK(dir.compare(dir.size() - 10, 10, L"FluxPhrase") == 0);
  CHECK(dir.back() != L'\\');

  // %APPDATA% 根：用环境变量对照；变量缺失时退化为"自带盘符根"的结构断言。
  wchar_t env_buf[MAX_PATH] = {};
  const DWORD env_n = GetEnvironmentVariableW(L"APPDATA", env_buf, MAX_PATH);
  if (env_n > 0 && env_n < MAX_PATH) {
    std::wstring root(env_buf, env_n);
    while (!root.empty() && root.back() == L'\\') root.pop_back();
    CHECK(!root.empty());
    CHECK(dir.size() > root.size());
    if (dir.size() > root.size()) {
      CHECK(dir.compare(0, root.size(), root) == 0);      // 以 %APPDATA% 开头
      CHECK(dir.compare(root.size(), 1, L"\\") == 0);     // 根之后有分隔符
      CHECK(dir.compare(root.size() + 1, dir.size() - root.size() - 1,
                        L"FluxPhrase") == 0);             // 根之下就是 FluxPhrase
    }
  }
  CHECK(dir.size() > 2 && dir[1] == L':');  // 绝对路径（盘符）

  // 文件路径 = 目录 + "\config.yaml"。
  CHECK(path.size() > dir.size());
  if (path.size() > dir.size()) {
    CHECK(path.compare(0, dir.size(), dir) == 0);
    CHECK(path.compare(dir.size(), 1, L"\\") == 0);  // 目录与文件名之间的分隔符
    CHECK(path.compare(dir.size() + 1, std::wstring::npos, L"config.yaml") == 0);
  }
  // 回归红线：缺分隔符会退化成 "FluxPhraseconfig.yaml"。
  CHECK(path.find(L"FluxPhraseconfig.yaml") == std::wstring::npos);
  CHECK(path.size() >= 22);
  if (path.size() >= 22) {
    CHECK(path.compare(path.size() - 22, 22, L"FluxPhrase\\config.yaml") == 0);
  }
}
