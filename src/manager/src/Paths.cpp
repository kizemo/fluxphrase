#include "fluxmanager/Paths.h"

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

}  // namespace fluxmanager
