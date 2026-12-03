#include "harness.h"
#include "fluxlogging/Logging.h"

#include <windows.h>

#include <cstddef>
#include <fstream>
#include <iterator>
#include <string>

using fluxphrase::logging::Level;
using fluxphrase::logging::Logger;

namespace {

// 本文件自带的小助手：不依赖 test/fixtures 夹具目录，全部临时文件落在 %TEMP%，
// 也绝不读写真实用户数据（%LOCALAPPDATA%\FluxPhrase\logs\ 等一律不碰）。
std::wstring TempPath(const wchar_t* name) {
  wchar_t buf[MAX_PATH];
  const DWORD n = GetTempPathW(MAX_PATH, buf);
  if (n == 0 || n >= MAX_PATH) return std::wstring();
  return std::wstring(buf, n) + L"fluxphrase-m1-log-" + name;
}

bool FileExists(const std::wstring& path) {
  const DWORD attr = GetFileAttributesW(path.c_str());
  return attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_DIRECTORY);
}

bool DirExists(const std::wstring& path) {
  const DWORD attr = GetFileAttributesW(path.c_str());
  return attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY);
}

std::string ReadAllBytes(const std::wstring& path) {
  std::ifstream f(path, std::ios::binary);
  if (!f) return std::string();
  return std::string((std::istreambuf_iterator<char>(f)),
                     std::istreambuf_iterator<char>());
}

std::size_t FileSize(const std::wstring& path) {
  WIN32_FILE_ATTRIBUTE_DATA data;
  if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &data)) return 0;
  return (std::size_t)data.nFileSizeLow;
}

int CountChar(const std::string& s, char c) {
  int n = 0;
  for (std::size_t i = 0; i < s.size(); ++i) {
    if (s[i] == c) ++n;
  }
  return n;
}

bool IsAsciiDigit(char c) { return c >= '0' && c <= '9'; }

// 行首时间戳形状：YYYY-MM-DD HH:MM:SS.mmm（共 23 字节，毫秒补零到 3 位）。
bool MatchesTimestampPrefix(const std::string& s) {
  if (s.size() < 23) return false;
  const char* p = s.c_str();
  for (int i = 0; i < 4; ++i) { if (!IsAsciiDigit(p[i])) return false; }
  if (p[4] != '-') return false;
  for (int i = 5; i < 7; ++i) { if (!IsAsciiDigit(p[i])) return false; }
  if (p[7] != '-') return false;
  for (int i = 8; i < 10; ++i) { if (!IsAsciiDigit(p[i])) return false; }
  if (p[10] != ' ') return false;
  for (int i = 11; i < 13; ++i) { if (!IsAsciiDigit(p[i])) return false; }
  if (p[13] != ':') return false;
  for (int i = 14; i < 16; ++i) { if (!IsAsciiDigit(p[i])) return false; }
  if (p[16] != ':') return false;
  for (int i = 17; i < 19; ++i) { if (!IsAsciiDigit(p[i])) return false; }
  if (p[19] != '.') return false;
  for (int i = 20; i < 23; ++i) { if (!IsAsciiDigit(p[i])) return false; }
  return true;
}

}  // namespace

// 用例 1：级别过滤 + 行格式 + ParseLevel 契约 + 未打开的 logger 是安全空操作。
TEST_CASE(logging_filters_below_min_level) {
  const std::wstring p = TempPath(L"filter.log");
  CHECK(!p.empty());
  if (p.empty()) return;
  DeleteFileW(p.c_str());

  Logger lg;
  // 未 Open 的 logger：Write 必须是安全空操作（不建文件、不崩、不抛异常）。
  lg.Write(Level::kError, L"未打开不应落盘");
  CHECK(!FileExists(p));

  CHECK(lg.Open(p, Level::kError));
  CHECK(FileExists(p));           // Open 成功即建出日志文件
  CHECK(lg.path() == p);
  CHECK(lg.min_level() == Level::kError);

  lg.Write(Level::kDebug, L"调试不应出现");
  lg.Write(Level::kInfo, L"信息不应出现");
  lg.Write(Level::kWarn, L"警告不应出现");
  lg.Write(Level::kError, L"这条应该出现");
  lg.Close();

  const std::string bytes = ReadAllBytes(p);
  CHECK(!bytes.empty());
  // 字面量自守卫：源文件是 UTF-8(BOM)，宽字面量必须是 6 个汉字、窄 u8 字面量
  // 必须是 18 个 UTF-8 字节；否则说明源码被按 ANSI 代码页解码了，后面两条断言会假绿。
  // 断言里用常量而不是内联 u8 字面量：MSVC 会把被字符串化的宏实参转成执行字符集，
  // 内联中文会变成 FAIL 消息里的乱码，常量名让失败消息保持 ASCII。
  const std::string kDebugMsg = u8"调试不应出现";
  const std::string kInfoMsg = u8"信息不应出现";
  const std::string kWarnMsg = u8"警告不应出现";
  const std::string kErrorMsg = u8"这条应该出现";
  CHECK(std::wstring(L"这条应该出现").size() == 6);
  CHECK(kErrorMsg.size() == 18);

  CHECK(bytes.find(kDebugMsg) == std::string::npos);
  CHECK(bytes.find(kInfoMsg) == std::string::npos);
  CHECK(bytes.find(kWarnMsg) == std::string::npos);
  CHECK(bytes.find(kErrorMsg) != std::string::npos);

  // 行格式：<本地时间> [级别] <消息>；级别名大写。
  CHECK(MatchesTimestampPrefix(bytes));
  CHECK(bytes.find(" [ERROR] ") != std::string::npos);
  CHECK(bytes.find(" [INFO] ") == std::string::npos);
  CHECK(bytes.find(" [DEBUG] ") == std::string::npos);
  CHECK(bytes.find(" [WARN] ") == std::string::npos);
  CHECK_EQ(CountChar(bytes, '\n'), 1);  // 只落了一条消息

  // ParseLevel 契约：大小写不敏感命中 debug/info/warn/error；非法值 ⇒ false。
  Level lvl = Level::kError;
  CHECK(fluxphrase::logging::ParseLevel(L"DEBUG", &lvl));
  CHECK(lvl == Level::kDebug);
  CHECK(fluxphrase::logging::ParseLevel(L"Info", &lvl));
  CHECK(lvl == Level::kInfo);
  CHECK(fluxphrase::logging::ParseLevel(L"warn", &lvl));
  CHECK(lvl == Level::kWarn);
  CHECK(fluxphrase::logging::ParseLevel(L"ERROR", &lvl));
  CHECK(lvl == Level::kError);
  CHECK(!fluxphrase::logging::ParseLevel(L"verbose", &lvl));
  CHECK(lvl == Level::kError);  // 非法值回落 kError

  // SetMinLevel 立即生效。
  lg.SetMinLevel(Level::kInfo);
  CHECK(lg.min_level() == Level::kInfo);

  DeleteFileW(p.c_str());
}

// 用例 2：中文按 UTF-8 字节落盘（无 BOM）+ 追加模式（后开的 logger 不截断前一个）。
TEST_CASE(logging_writes_utf8_chinese) {
  const std::wstring p = TempPath(L"utf8.log");
  CHECK(!p.empty());
  if (p.empty()) return;
  DeleteFileW(p.c_str());

  Logger lg;
  CHECK(lg.Open(p, Level::kDebug));
  lg.Write(Level::kInfo, L"启动成功");
  lg.Close();

  std::string bytes = ReadAllBytes(p);
  CHECK(!bytes.empty());
  // 字面量自守卫（同用例 1）：4 个汉字 / 12 个 UTF-8 字节。
  const std::string kStartMsg = u8"启动成功";
  const std::string kSecondMsg = u8"第二条";
  CHECK(std::wstring(L"启动成功").size() == 4);
  CHECK(kStartMsg.size() == 12);
  CHECK(bytes.find(kStartMsg) != std::string::npos);
  // 无 BOM：用 compare 而不是下标访问（空文件/短文件都不越界）。
  CHECK(bytes.compare(0, 3, "\xEF\xBB\xBF") != 0);
  CHECK(bytes.find(" [INFO] ") != std::string::npos);
  CHECK_EQ(CountChar(bytes, '\n'), 1);

  // 追加模式：再开一个 logger 写第二条，前一条不能被截断。
  Logger lg2;
  CHECK(lg2.Open(p, Level::kDebug));
  lg2.Write(Level::kWarn, L"第二条");
  lg2.Close();

  bytes = ReadAllBytes(p);
  CHECK(bytes.find(kStartMsg) != std::string::npos);
  CHECK(bytes.find(kSecondMsg) != std::string::npos);
  CHECK(bytes.find(" [WARN] ") != std::string::npos);
  CHECK(bytes.find(kStartMsg) < bytes.find(kSecondMsg));  // 追加 ⇒ 顺序不变
  CHECK_EQ(CountChar(bytes, '\n'), 2);

  DeleteFileW(p.c_str());
}

// 用例 3：超过 max_bytes 即滚动；keep=2 时备份恰好是 .1/.2，绝不出现 .3。
// 与挂钟无关：时间戳长度恒为 23 字节，滚动只看字节数。
TEST_CASE(logging_rotates_when_exceeding_max_bytes) {
  const std::wstring p = TempPath(L"roll.log");
  const std::wstring b1 = p + L".1";
  const std::wstring b2 = p + L".2";
  const std::wstring b3 = p + L".3";
  const std::size_t kMax = 128;
  DeleteFileW(p.c_str());
  DeleteFileW(b1.c_str());
  DeleteFileW(b2.c_str());
  DeleteFileW(b3.c_str());

  Logger lg;
  CHECK(lg.Open(p, Level::kDebug, kMax, 2));
  // 每行 = 23(时间戳) + 8("[INFO] ") + 32(正文) + 1(换行) = 64 字节。
  const std::wstring msg = L"0123456789abcdef0123456789abcdef";
  for (int i = 0; i < 50; ++i) lg.Write(Level::kInfo, msg);
  lg.Close();

  CHECK(FileExists(p));    // 当前文件
  CHECK(FileExists(b1));   // 已滚动
  CHECK(FileExists(b2));   // keep=2 ⇒ 保留 .2
  CHECK(!FileExists(b3));  // keep=2 ⇒ 绝不产生 .3
  CHECK(FileSize(p) <= kMax);  // 写前判断 ⇒ 当前文件不超过 max_bytes

  // 备份里确实是先前写进去的行（滚动不是把文件清空）。
  const std::string backup = ReadAllBytes(b1);
  CHECK(!backup.empty());
  CHECK(backup.find("0123456789abcdef") != std::string::npos);
  CHECK(backup.find(" [INFO] ") != std::string::npos);

  DeleteFileW(p.c_str());
  DeleteFileW(b1.c_str());
  DeleteFileW(b2.c_str());
  DeleteFileW(b3.c_str());
}

// 用例 4：Open 逐级创建缺失的父目录（缺两级也要能建）+ 失败时不抛异常
//          + 默认日志路径（%LOCALAPPDATA%\FluxPhrase\logs\fluxphrase.log）取路径不落盘。
TEST_CASE(logging_creates_missing_directory) {
  const std::wstring base = TempPath(L"nested");
  const std::wstring dir1 = base + L"\\level1";
  const std::wstring dir2 = dir1 + L"\\level2";
  RemoveDirectoryW(dir2.c_str());
  RemoveDirectoryW(dir1.c_str());
  RemoveDirectoryW(base.c_str());
  const std::wstring p = dir2 + L"\\a.log";
  DeleteFileW(p.c_str());

  Logger lg;
  CHECK(lg.Open(p, Level::kInfo));  // 父目录缺两级也必须逐级建出来
  lg.Write(Level::kInfo, L"x");
  lg.Close();
  CHECK(FileExists(p));
  CHECK(DirExists(dir1));
  CHECK(DirExists(dir2));

  // Open 失败必须返回 false 且不抛异常：父级是一个已存在的文件。
  const std::wstring blocker = TempPath(L"blocker.bin");
  {
    std::ofstream f(blocker, std::ios::binary | std::ios::trunc);
    f << "x";
  }
  Logger bad;
  CHECK(!bad.Open(blocker + L"\\sub\\bad.log", Level::kInfo));
  CHECK(bad.path().empty());
  DeleteFileW(blocker.c_str());

  // 默认日志路径：%LOCALAPPDATA%\FluxPhrase\logs\fluxphrase.log。
  // 先记下 %LOCALAPPDATA%\FluxPhrase 在磁盘上是否存在，取路径后状态必须不变。
  wchar_t env_buf[MAX_PATH] = {};
  const DWORD env_n = GetEnvironmentVariableW(L"LOCALAPPDATA", env_buf, MAX_PATH);
  std::wstring root;
  if (env_n > 0 && env_n < MAX_PATH) {
    root.assign(env_buf, env_n);
    while (!root.empty() && root.back() == L'\\') root.pop_back();
  }
  const std::wstring flux_dir =
      root.empty() ? std::wstring() : root + L"\\FluxPhrase";
  const bool existed_before = !flux_dir.empty() && DirExists(flux_dir);

  const std::wstring dir = fluxphrase::logging::DefaultLogDir();
  const std::wstring path = fluxphrase::logging::DefaultLogPath();
  CHECK(!dir.empty());
  CHECK(!path.empty());
  if (!dir.empty()) {
    // 结尾必须是 FluxPhrase\logs，且不带尾分隔符（与 flux-config 的口径一致）。
    const std::wstring kTail = L"FluxPhrase\\logs";
    CHECK(dir.size() > kTail.size());
    if (dir.size() > kTail.size()) {
      CHECK(dir.compare(dir.size() - kTail.size(), kTail.size(), kTail) == 0);
    }
    CHECK(dir.back() != L'\\');
  }
  if (!path.empty() && !dir.empty()) {
    CHECK(path == dir + L"\\fluxphrase.log");          // 目录与文件名之间必须有分隔符
    CHECK(path.find(L"\\\\") == std::wstring::npos);  // 也不能多出分隔符
    CHECK(path.find(L"logsfluxphrase.log") == std::wstring::npos);  // 缺分隔符的回归红线
  }
  if (!flux_dir.empty()) {
    CHECK(DirExists(flux_dir) == existed_before);  // 取路径不得创建任何目录
    if (!existed_before) {
      CHECK(!DirExists(flux_dir));
      CHECK(!DirExists(flux_dir + L"\\logs"));
    }
    if (!root.empty() && dir.size() > root.size()) {
      CHECK(dir.compare(0, root.size(), root) == 0);  // 落在 %LOCALAPPDATA% 之下
    }
  }

  // 清理
  DeleteFileW(p.c_str());
  RemoveDirectoryW(dir2.c_str());
  RemoveDirectoryW(dir1.c_str());
  RemoveDirectoryW(base.c_str());
}
