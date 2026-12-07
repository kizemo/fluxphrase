#include "fluxlogging/Logging.h"

#include <windows.h>
#include <shlobj.h>

#include <cstddef>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <string>

namespace fluxphrase {
namespace logging {
namespace {

// 备份份数上限：防止 keep+1 溢出，也让"超出 keep 的最旧备份"清理有明确边界。
constexpr int kMaxKeep = 1000;

// flux-logging 自带的 UTF-8 转换（不依赖 phrase-core，保持本库自洽）。
// WideCharToMultiByte(CP_UTF8) 不会写 BOM，落盘即"UTF-8 无 BOM"。
std::string ToUtf8(const std::wstring& s) {
  if (s.empty()) return std::string();
  int n = WideCharToMultiByte(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0,
                              nullptr, nullptr);
  if (n <= 0) return std::string();
  std::string out((size_t)n, '\0');
  WideCharToMultiByte(CP_UTF8, 0, s.c_str(), (int)s.size(), out.data(), n, nullptr,
                      nullptr);
  return out;
}

// ASCII 大小写无关比较（只折叠 A-Z，非 ASCII 一律按原样比较）。
bool EqualsIgnoreCaseAscii(const std::wstring& a, const wchar_t* b) {
  size_t i = 0;
  for (; i < a.size() && b[i] != L'\0'; ++i) {
    wchar_t ca = a[i];
    if (ca >= L'A' && ca <= L'Z') ca = (wchar_t)(ca - L'A' + L'a');
    wchar_t cb = b[i];
    if (cb >= L'A' && cb <= L'Z') cb = (wchar_t)(cb - L'A' + L'a');
    if (ca != cb) return false;
  }
  return i == a.size() && b[i] == L'\0';
}

// 写进日志行的级别名（大写）。
const wchar_t* LevelName(Level level) {
  switch (level) {
    case Level::kDebug:
      return L"DEBUG";
    case Level::kInfo:
      return L"INFO";
    case Level::kWarn:
      return L"WARN";
    case Level::kError:
      return L"ERROR";
  }
  return L"ERROR";
}

bool FileExists(const std::wstring& path) {
  const DWORD attr = GetFileAttributesW(path.c_str());
  return attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_DIRECTORY);
}

// 当前文件字节数；文件不存在时按 0 算。
std::size_t CurrentFileSize(const std::wstring& path) {
  WIN32_FILE_ATTRIBUTE_DATA data;
  if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &data)) return 0;
  const unsigned long long size =
      ((unsigned long long)data.nFileSizeHigh << 32) | data.nFileSizeLow;
  return (std::size_t)size;
}

// 备份文件名：<path>.<序号>（.1 是最近的一次滚动）。
std::wstring BackupPath(const std::wstring& path, int index) {
  return path + L"." + std::to_wstring(index);
}

// 逐级创建缺失的父目录：CreateDirectoryW 只能建一级，所以这里一级一级建。
// 支持父目录缺两级以上（%LOCALAPPDATA%\FluxPhrase\logs 这种形状）。
bool EnsureParentDirs(const std::wstring& file_path) {
  const size_t sep = file_path.find_last_of(L'\\');
  if (sep == std::wstring::npos) return true;  // 相对路径：没有父目录
  const std::wstring dir = file_path.substr(0, sep);
  if (dir.empty()) return true;                 // 形如 "\file.log"

  size_t i = 0;
  if (dir.size() >= 2 && dir[1] == L':') {
    i = 2;                                      // 跳过 "C:"
    if (i < dir.size() && dir[i] == L'\\') ++i;  // 再跳过盘符根的分隔符
  } else if (dir.size() >= 2 && dir[0] == L'\\' && dir[1] == L'\\') {
    // UNC：\\server\share\... —— share 根一定已存在，从 share 之后开始建。
    const size_t share_end = dir.find(L'\\', 2);
    i = (share_end == std::wstring::npos) ? dir.size() : share_end + 1;
  }

  for (; i <= dir.size(); ++i) {
    if (i != dir.size() && dir[i] != L'\\') continue;
    if (i == 0) continue;
    const std::wstring part = dir.substr(0, i);
    if (part.empty()) continue;
    if (CreateDirectoryW(part.c_str(), nullptr)) continue;
    const DWORD err = GetLastError();
    if (err == ERROR_ALREADY_EXISTS) continue;  // 已存在即视为就绪
    return false;                               // 其它错误留给随后的开文件去暴露
  }
  return true;
}

// 行格式：2026-12-03 20:30:00.123 [INFO] message\n（本地时间，毫秒补零到 3 位）。
std::string FormatLine(Level level, const std::wstring& message) {
  SYSTEMTIME st;
  GetLocalTime(&st);
  std::wostringstream ss;
  ss << std::setfill(L'0') << std::setw(4) << st.wYear << L'-' << std::setw(2)
     << st.wMonth << L'-' << std::setw(2) << st.wDay << L' ' << std::setw(2)
     << st.wHour << L':' << std::setw(2) << st.wMinute << L':' << std::setw(2)
     << st.wSecond << L'.' << std::setw(3) << st.wMilliseconds << L" [";
  ss << LevelName(level) << L"] " << message << L"\n";
  return ToUtf8(ss.str());
}

// 滚动：path -> path.1 -> path.2 -> ...，越出 keep 的最旧备份删除。
// keep 必须被精确保留：keep=2 时备份恰好是 .1 与 .2，绝不会出现 .3。
void RotateLogFile(const std::wstring& path, int keep) {
  if (keep <= 0) {
    // keep=0：不留备份，直接丢弃当前文件。
    DeleteFileW(path.c_str());
    return;
  }
  DeleteFileW(BackupPath(path, keep).c_str());      // 即将越界的最旧备份
  DeleteFileW(BackupPath(path, keep + 1).c_str());  // 上一次 keep 更大时的残留
  for (int i = keep - 1; i >= 1; --i) {
    const std::wstring from = BackupPath(path, i);
    if (!FileExists(from)) continue;
    MoveFileExW(from.c_str(), BackupPath(path, i + 1).c_str(),
                MOVEFILE_REPLACE_EXISTING);
  }
  if (FileExists(path)) {
    MoveFileExW(path.c_str(), BackupPath(path, 1).c_str(),
                MOVEFILE_REPLACE_EXISTING);
  }
}

}  // namespace

bool ParseLevel(const std::wstring& text, Level* out) {
  Level level = Level::kError;
  if (EqualsIgnoreCaseAscii(text, L"debug")) {
    level = Level::kDebug;
  } else if (EqualsIgnoreCaseAscii(text, L"info")) {
    level = Level::kInfo;
  } else if (EqualsIgnoreCaseAscii(text, L"warn")) {
    level = Level::kWarn;
  } else if (EqualsIgnoreCaseAscii(text, L"error")) {
    level = Level::kError;
  } else {
    if (out) *out = Level::kError;  // 非法值：调用方据此回落默认
    return false;
  }
  if (out) *out = level;
  return true;
}

std::wstring DefaultLogDir() {
  wchar_t buf[MAX_PATH];
  // 刻意**不带** CSIDL_FLAG_CREATE：取路径不允许在磁盘上创建目录。
  if (SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, SHGFP_TYPE_CURRENT,
                       buf) != S_OK) {
    return std::wstring();
  }
  std::wstring dir(buf);
  if (dir.empty()) return dir;
  while (dir.size() > 1 && dir.back() == L'\\') dir.pop_back();
  dir += L"\\FluxPhrase\\logs";
  return dir;
}

std::wstring DefaultLogPath() {
  // 环境变量 FLUXPHRASE_LOG_PATH：测试探针把日志写进自己的目录，
  // 避免与用户已安装的实例共用同一个日志文件（未设置时行为完全不变）。
  {
    wchar_t buf[1024] = {};
    const DWORD n = GetEnvironmentVariableW(L"FLUXPHRASE_LOG_PATH", buf, 1024);
    if (n > 0 && n < 1024) return std::wstring(buf, n);
  }
  const std::wstring dir = DefaultLogDir();
  if (dir.empty()) return std::wstring();
  // dir 不带尾分隔符（见 DefaultLogDir），这里必须自己补一个，
  // 否则会拼成 "...\logsfluxphrase.log"。
  return dir + L"\\fluxphrase.log";
}

Logger::Logger() = default;
Logger::~Logger() = default;

bool Logger::Open(const std::wstring& path, Level min_level,
                  std::size_t max_bytes, int keep) {
  std::lock_guard<std::mutex> lock(mutex_);
  try {
    path_.clear();
    if (path.empty()) return false;
    if (!EnsureParentDirs(path)) return false;
    {
      // 试开一次：打不开就是"这条路径不可写"，返回 false 让调用方降级为无日志。
      std::ofstream probe(path, std::ios::binary | std::ios::app);
      if (!probe) return false;
    }
    path_ = path;
    min_level_ = min_level;
    max_bytes_ = max_bytes;
    keep_ = (keep < 0) ? 0 : (keep > kMaxKeep ? kMaxKeep : keep);
    return true;
  } catch (...) {
    path_.clear();
    return false;  // 日志初始化失败绝不能把异常抛给调用方
  }
}

void Logger::SetMinLevel(Level level) {
  std::lock_guard<std::mutex> lock(mutex_);
  min_level_ = level;
}

Level Logger::min_level() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return min_level_;
}

void Logger::Write(Level level, const std::wstring& message) {
  std::lock_guard<std::mutex> lock(mutex_);
  try {
    if (path_.empty()) return;       // 未 Open / 已 Close：安全空操作
    if (level < min_level_) return;  // 级别过滤

    const std::string line = FormatLine(level, message);
    const std::size_t size = CurrentFileSize(path_);
    // 写前判断："当前大小 + 本行字节数"超限就先滚动。
    // size == 0（还没有内容）时不滚：空文件没有可保留的内容。
    if (max_bytes_ > 0 && size > 0 && size + line.size() > max_bytes_) {
      RotateLogFile(path_, keep_);
    }

    std::ofstream f(path_, std::ios::binary | std::ios::app);
    if (!f) return;  // 打不开：静默丢弃这一行，不影响主流程
    f.write(line.data(), (std::streamsize)line.size());
    f.flush();
    f.close();
  } catch (...) {
    // 日志失败绝不能把异常抛给调用方。
  }
}

void Logger::Close() {
  std::lock_guard<std::mutex> lock(mutex_);
  path_.clear();  // 之后的 Write() 是空操作
}

const std::wstring& Logger::path() const { return path_; }

}  // namespace logging
}  // namespace fluxphrase
