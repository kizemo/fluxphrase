#pragma once

// 短语对话框：内容（多行）/ 编码 / 分类下拉 + 内联错误。
// 自建模态循环；只由 ManagerWindow 调用。

#include <windows.h>

#include <cstdint>
#include <string>

#include "phrasecore/Model.h"

namespace fluxmanager {

struct PhraseDialogSeed {
  std::wstring content;
  std::wstring code;
  int64_t category_id = 0;
};

struct PhraseDialogResult {
  std::wstring content;
  std::wstring code;
  int64_t category_id = 0;
  bool accepted = false;
};

// 返回值 = result->accepted。dpi 由调用方传入（ManagerWindow 保存的当前 dpi）。
bool ShowPhraseDialog(HWND owner, int dpi, bool editing, const phrasecore::Library& library,
                      const PhraseDialogSeed& seed, PhraseDialogResult* result);

}  // namespace fluxmanager
