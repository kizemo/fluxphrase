#include "fluxmanager/Paths.h"

#include <windows.h>

#include <cstddef>

namespace fluxmanager {
namespace {

bool IsSeparator(wchar_t c) { return c == L'\\' || c == L'/'; }

}  // namespace

std::wstring JoinPath(const std::wstring& dir, const std::wstring& name) {
  if (dir.empty()) return name;
  if (name.empty()) return dir;

  // 只保留一个分隔符：跳过 name 起始的分隔符，再按需在 dir 末尾补一个。
  std::size_t begin = 0;
  while (begin < name.size() && IsSeparator(name[begin])) ++begin;
  if (begin == name.size()) return dir;  // name 只有分隔符

  std::wstring result = dir;
  if (!IsSeparator(result.back())) result.push_back(L'\\');
  result.append(name, begin, std::wstring::npos);
  return result;
}

std::wstring PhrasesPathFor(const std::wstring& config_path) {
  const std::size_t sep = config_path.find_last_of(L"\\/");
  if (sep == std::wstring::npos) return L"phrases.yaml";
  return JoinPath(config_path.substr(0, sep + 1), L"phrases.yaml");
}

// 规范化后按 Windows 语义比较（大小写不敏感）。
// GetFullPathNameW 失败或路径过长 ⇒ 退回原串比较，不因此判定为同一文件。
bool SameFilePath(const std::wstring& a, const std::wstring& b) {
  if (a.empty() || b.empty()) return false;
  wchar_t fa[MAX_PATH] = {};
  wchar_t fb[MAX_PATH] = {};
  const DWORD na = GetFullPathNameW(a.c_str(), MAX_PATH, fa, nullptr);
  const DWORD nb = GetFullPathNameW(b.c_str(), MAX_PATH, fb, nullptr);
  if (na == 0 || nb == 0 || na >= MAX_PATH || nb >= MAX_PATH) {
    return CompareStringOrdinal(a.c_str(), -1, b.c_str(), -1, TRUE) == CSTR_EQUAL;
  }
  return CompareStringOrdinal(fa, -1, fb, -1, TRUE) == CSTR_EQUAL;
}

}  // namespace fluxmanager
