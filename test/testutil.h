#pragma once
#include <windows.h>
#include <atomic>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

extern std::wstring g_fixtureRoot;

namespace testutil {

inline std::wstring FixturePath(const std::wstring& name) {
  return g_fixtureRoot + L"\\" + name;
}

inline bool FileExists(const std::wstring& path) {
  DWORD attr = GetFileAttributesW(path.c_str());
  return attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_DIRECTORY);
}

inline std::string ReadFileBytes(const std::wstring& path) {
  std::ifstream f(path, std::ios::binary);
  if (!f) return std::string();
  return std::string((std::istreambuf_iterator<char>(f)),
                     std::istreambuf_iterator<char>());
}

inline bool WriteFileBytes(const std::wstring& path, const std::string& bytes) {
  std::ofstream f(path, std::ios::binary | std::ios::trunc);
  if (!f) return false;
  f.write(bytes.data(), (std::streamsize)bytes.size());
  return f.good();
}

// ---- Task 2 临时目录助手：全部落在 %TEMP% 下，绝不触碰 %APPDATA% ----

// %TEMP%\fluxphrase-tests-<tag>-<pid>-<n>；每次调用产生不同目录。
inline std::wstring MakeTempDir(const std::wstring& tag) {
  static std::atomic<unsigned long> counter{0};
  const unsigned long n = counter.fetch_add(1);
  std::error_code ec;
  std::filesystem::path base = std::filesystem::temp_directory_path(ec);
  std::wstring name = L"fluxphrase-tests-";
  if (!tag.empty()) {
    name += tag;
    name += L"-";
  }
  name += std::to_wstring(GetCurrentProcessId());
  name += L"-";
  name += std::to_wstring(n);
  std::filesystem::path dir = base / name;
  std::filesystem::create_directories(dir, ec);
  return dir.wstring();
}

// 递归删除整棵目录树；出错返回 false（目录不存在视为成功）。
inline bool RemoveTree(const std::wstring& dir) {
  std::error_code ec;
  std::filesystem::remove_all(dir, ec);
  return !ec;
}

// 简易通配符匹配：支持 '*' 与 '?'。
inline bool WildcardMatch(const std::wstring& text, const std::wstring& pattern) {
  std::size_t si = 0, pi = 0;
  std::size_t star = std::wstring::npos, star_match = 0;
  while (si < text.size()) {
    if (pi < pattern.size() && (pattern[pi] == L'?' || pattern[pi] == text[si])) {
      ++si;
      ++pi;
    } else if (pi < pattern.size() && pattern[pi] == L'*') {
      star = pi++;
      star_match = si;
    } else if (star != std::wstring::npos) {
      pi = star + 1;
      si = ++star_match;
    } else {
      return false;
    }
  }
  while (pi < pattern.size() && pattern[pi] == L'*') ++pi;
  return pi == pattern.size();
}

// 目录内匹配 glob 的普通文件数（不含子目录）。pattern 形如 L"*.tmp-*"。
inline int CountFilesMatching(const std::wstring& dir, const std::wstring& pattern) {
  std::error_code ec;
  std::filesystem::directory_iterator it(dir, ec);
  if (ec) return 0;
  int count = 0;
  for (const auto& entry : it) {
    std::error_code file_ec;
    if (!entry.is_regular_file(file_ec)) continue;
    if (WildcardMatch(entry.path().filename().wstring(), pattern)) ++count;
  }
  return count;
}

// 目录内首个匹配 glob 的普通文件字节（不含子目录）；无匹配返回空串。
inline std::string FindFileBytes(const std::wstring& dir, const std::wstring& pattern) {
  std::error_code ec;
  std::filesystem::directory_iterator it(dir, ec);
  if (ec) return std::string();
  for (const auto& entry : it) {
    std::error_code file_ec;
    if (!entry.is_regular_file(file_ec)) continue;
    if (WildcardMatch(entry.path().filename().wstring(), pattern))
      return ReadFileBytes(entry.path().wstring());
  }
  return std::string();
}

}  // namespace testutil
