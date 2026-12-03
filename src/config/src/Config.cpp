#include "fluxconfig/Config.h"

#include <windows.h>
#include <shlobj.h>
#include <yaml-cpp/yaml.h>

#include <cstring>
#include <ctime>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <string>

namespace fluxphrase {
namespace config {
namespace {

// flux-config 自带的 UTF-8 转换（不依赖 phrase-core，保持本库自洽）。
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

std::wstring FromUtf8(const std::string& s) {
  if (s.empty()) return std::wstring();
  int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
  if (n <= 0) return std::wstring();
  std::wstring out((size_t)n, L'\0');
  MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), out.data(), n);
  return out;
}

std::string ToLowerAscii(std::string s) {
  for (char& c : s) {
    if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
  }
  return s;
}

bool FileExists(const std::wstring& path) {
  const DWORD attr = GetFileAttributesW(path.c_str());
  return attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_DIRECTORY);
}

// 写盘前确保父目录存在（%APPDATA%\FluxPhrase 首次运行时还没有）。
void EnsureParentDir(const std::wstring& path) {
  const size_t pos = path.find_last_of(L'\\');
  if (pos == std::wstring::npos || pos == 0) return;  // 相对路径或盘符根
  const std::wstring dir = path.substr(0, pos);
  if (dir.empty()) return;
  if (CreateDirectoryW(dir.c_str(), nullptr)) return;
  // 已存在即视为就绪；其它错误留给随后的文件打开去暴露。
}

// 备份名用的本地时间戳，例如 20261203-210233。
std::wstring TimestampSuffix() {
  const time_t now = time(nullptr);
  struct tm tm_buf;
  localtime_s(&tm_buf, &now);
  std::wostringstream ss;
  ss << std::setfill(L'0') << std::setw(4) << (tm_buf.tm_year + 1900)
     << std::setw(2) << (tm_buf.tm_mon + 1) << std::setw(2) << tm_buf.tm_mday << L'-'
     << std::setw(2) << tm_buf.tm_hour << std::setw(2) << tm_buf.tm_min
     << std::setw(2) << tm_buf.tm_sec;
  return ss.str();
}

bool WriteConfigYaml(std::ostream& out, const Config& cfg) {
  YAML::Emitter emitter;
  emitter << YAML::BeginMap;
  emitter << YAML::Key << "version" << YAML::Value << cfg.version;
  emitter << YAML::Key << "log_level" << YAML::Value
         << ToUtf8(LogLevelName(cfg.log_level));
  emitter << YAML::Key << "hotkey" << YAML::Value << ToUtf8(cfg.hotkey);
  emitter << YAML::Key << "inject_mode" << YAML::Value << ToUtf8(cfg.inject_mode);
  emitter << YAML::Key << "panel_x" << YAML::Value << cfg.panel_x;
  emitter << YAML::Key << "panel_y" << YAML::Value << cfg.panel_y;
  emitter << YAML::EndMap;
  if (!emitter.good()) return false;
  const char* data = emitter.c_str();
  out.write(data, (std::streamsize)std::strlen(data));
  out.put('\n');
  return out.good();
}

}  // namespace

LogLevel ParseLogLevel(const std::wstring& text, bool* ok) {
  const std::string lower = ToLowerAscii(ToUtf8(text));
  if (lower == "debug") {
    if (ok) *ok = true;
    return LogLevel::kDebug;
  }
  if (lower == "info") {
    if (ok) *ok = true;
    return LogLevel::kInfo;
  }
  if (lower == "warn") {
    if (ok) *ok = true;
    return LogLevel::kWarn;
  }
  if (lower == "error") {
    if (ok) *ok = true;
    return LogLevel::kError;
  }
  if (ok) *ok = false;  // 非法值：调用方据此知道字段要回落默认
  return LogLevel::kError;
}

const wchar_t* LogLevelName(LogLevel level) {
  switch (level) {
    case LogLevel::kDebug:
      return L"debug";
    case LogLevel::kInfo:
      return L"info";
    case LogLevel::kWarn:
      return L"warn";
    case LogLevel::kError:
      return L"error";
  }
  return L"error";
}

std::wstring DefaultConfigDir() {
  wchar_t buf[MAX_PATH];
  if (SHGetFolderPathW(nullptr, CSIDL_APPDATA | CSIDL_FLAG_CREATE, nullptr,
                       SHGFP_TYPE_CURRENT, buf) != S_OK) {
    return std::wstring();
  }
  std::wstring dir(buf);
  if (dir.empty()) return dir;
  if (dir.back() != L'\\') dir += L'\\';
  dir += L"FluxPhrase";
  return dir;
}

std::wstring DefaultConfigPath() {
  const std::wstring dir = DefaultConfigDir();
  if (dir.empty()) return std::wstring();
  // dir 不带尾分隔符（见 DefaultConfigDir），这里必须自己补一个，
  // 否则会拼成 "...\FluxPhraseconfig.yaml"。
  return dir + L"\\config.yaml";
}

bool SaveConfig(const std::wstring& path, const Config& cfg) {
  std::ostringstream buf;
  if (!WriteConfigYaml(buf, cfg)) return false;  // 序列化失败时不触碰旧文件
  EnsureParentDir(path);
  std::ofstream f(path, std::ios::binary | std::ios::trunc);
  if (!f) return false;
  f << buf.str();
  f.flush();
  const bool flushed_ok = f.good();
  f.close();  // 关闭期失败也会置 failbit，必须在这里取状态
  return flushed_ok && !f.fail();
}

bool LoadConfig(const std::wstring& path, Config& out) {
  Config tmp;  // 默认值
  std::ifstream f(path, std::ios::binary);
  if (!f) {
    out = tmp;
    return false;  // 缺文件：false，不备份
  }
  try {
    YAML::Node root = YAML::Load(f);
    if (!root.IsMap()) {
      out = Config();
      return false;  // 不是映射：坏文件
    }
    // version 是文件级契约：缺失或 != 1 一律判坏文件。
    int version = 0;
    bool version_ok = false;
    if (root["version"] && root["version"].IsScalar()) {
      try {
        version = root["version"].as<int>();
        version_ok = true;
      } catch (const YAML::Exception&) {
        version_ok = false;
      }
    }
    if (!version_ok || version != 1) {
      out = Config();
      return false;
    }
    tmp.version = version;

    // 单个字段非法只影响该字段：回落默认值，整体仍算读成功。
    if (root["log_level"] && root["log_level"].IsScalar()) {
      bool ok = false;
      const LogLevel level =
          ParseLogLevel(FromUtf8(root["log_level"].as<std::string>()), &ok);
      if (ok) tmp.log_level = level;
    }
    if (root["hotkey"] && root["hotkey"].IsScalar()) {
      try {
        tmp.hotkey = FromUtf8(root["hotkey"].as<std::string>());
      } catch (const YAML::Exception&) {
      }
    }
    if (root["inject_mode"] && root["inject_mode"].IsScalar()) {
      try {
        tmp.inject_mode = FromUtf8(root["inject_mode"].as<std::string>());
      } catch (const YAML::Exception&) {
      }
    }
    if (root["panel_x"] && root["panel_x"].IsScalar()) {
      try {
        tmp.panel_x = root["panel_x"].as<int>();
      } catch (const YAML::Exception&) {
      }
    }
    if (root["panel_y"] && root["panel_y"].IsScalar()) {
      try {
        tmp.panel_y = root["panel_y"].as<int>();
      } catch (const YAML::Exception&) {
      }
    }
  } catch (const YAML::Exception&) {
    out = Config();
    return false;  // YAML 解析失败：坏文件
  }
  out = tmp;
  return true;
}

bool BackupAndWriteDefault(const std::wstring& path, const Config& cfg) {
  if (FileExists(path)) {
    const std::wstring backup = path + L".corrupt-" + TimestampSuffix();
    if (!MoveFileExW(path.c_str(), backup.c_str(), MOVEFILE_REPLACE_EXISTING)) {
      return false;
    }
  }
  return SaveConfig(path, cfg);
}

}  // namespace config
}  // namespace fluxphrase
