#pragma once

// 短语对话框：内容（多行）/ 分类下拉 + 内联错误。
// 编码字段已按 M3 用户要求从界面移除：编辑沿用原 code，新建写空串（数据模型不变）。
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

// 分类下拉末尾「＋ 新建分类…」的回调：返回 true 表示已建好，*out_id 为新分类 id。
// 由调用方（ManagerWindow）实现，弹窗本身不碰 Session。
using PhraseDialogCreateCategory = bool (*)(void* context, HWND dialog, int64_t parent_id,
                                            int64_t* out_id);

// 返回值 = result->accepted。dpi 由调用方传入（ManagerWindow 保存的当前 dpi）。
// create_category 为空时下拉只有既有分类（编辑短语即如此）。
bool ShowPhraseDialog(HWND owner, int dpi, bool editing, const phrasecore::Library& library,
                      const PhraseDialogSeed& seed, PhraseDialogResult* result,
                      PhraseDialogCreateCategory create_category = nullptr,
                      void* create_context = nullptr);

}  // namespace fluxmanager
