#pragma once
#include <windows.h>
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

}  // namespace testutil