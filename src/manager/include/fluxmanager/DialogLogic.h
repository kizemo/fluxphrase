#pragma once

// 对话框纯逻辑：与 Win32 无关，可在测试工程里直接单测。
// 注意：本头文件严禁 include <windows.h>。

#include <cstdint>
#include <string>
#include <vector>

#include "phrasecore/Model.h"

namespace fluxmanager {

enum class FieldError {
  None = 0,
  EmptyContent,
  MultilineContent,
  EmptyCategoryName,
};

// 去首尾空白；除 iswspace 外把 U+3000（全角空格）也当空白。
std::wstring Trim(const std::wstring& text);

// 正文允许多行：只判 Trim 后是否为空。
FieldError ValidatePhraseText(const std::wstring& text, std::wstring* message = nullptr);
// 编码可为空；含 \r 或 \n 视为多行输入。
FieldError ValidateCode(const std::wstring& code, std::wstring* message = nullptr);
FieldError ValidateCategoryName(const std::wstring& name, std::wstring* message = nullptr);

bool IsDuplicateCategoryName(const phrasecore::Library& library, int64_t parent_id,
                             const std::wstring& name, int64_t exclude_id = 0);

// direction：-1 上移 / +1 下移；越界或 id 不存在时返回原序列。
// 计划 §10 Task 5 的测试以返回值比较，故此处用返回值 + const 引用
// （派工书 §4.1 的 void 写法与计划测试冲突，按 §0.1 以计划为准）。
std::vector<int64_t> MoveWithin(const std::vector<int64_t>& ids, int64_t id, int direction);

}  // namespace fluxmanager
