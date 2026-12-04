#pragma once

// 分类对话框：名称 / 父级下拉 + 内联错误；编辑态父级只读（无 ReparentCategory）。
// 自建模态循环；只由 ManagerWindow 调用。

#include <windows.h>

#include <cstdint>
#include <string>

#include "phrasecore/Model.h"

namespace fluxmanager {

struct CategoryDialogSeed {
  std::wstring name;
  int64_t parent_id = 0;
};

struct CategoryDialogResult {
  std::wstring name;
  int64_t parent_id = 0;
  bool accepted = false;
};

// self_id：编辑时为被编辑分类 id（重名检查与父级下拉排除自身）；新建传 0。
bool ShowCategoryDialog(HWND owner, int dpi, bool editing, const phrasecore::Library& library,
                        int64_t self_id, const CategoryDialogSeed& seed,
                        CategoryDialogResult* result);

}  // namespace fluxmanager
