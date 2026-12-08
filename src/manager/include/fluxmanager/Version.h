#pragma once

// 版本单一来源（M2-D17）：「关于」对话框与真机验收脚本共用 kVersion / FormatVersion()。
// 不复用 phrasecore\Version.h（那是 phrase-core 的库锚点 PhraseCoreVersion()）。

#include <string>

namespace fluxmanager {

inline constexpr wchar_t kVersion[] = L"1.2.0";

// 展示串：L"FluxPhrase " + kVersion。
std::wstring FormatVersion();

}  // namespace fluxmanager
