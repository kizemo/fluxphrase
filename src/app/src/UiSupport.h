#pragma once

// UI 支撑件：字体 / DPI / TaskDialog 包装 / 状态栏文本。
// 只被 app 使用；不含业务逻辑，便于 Task 5+ 复用。

#include <windows.h>

#include <string>

namespace fluxphrase::app {

// 按目标 dpi 生成界面字体（9pt，Microsoft YaHei UI / 系统消息字体）。
// 返回的 HFONT 由调用方 DeleteObject 释放；失败返回 nullptr。
HFONT CreateUiFont(int dpi);

// 状态栏第一格文本；status 为空时安全空操作。
void SetStatusText(HWND status, const std::wstring& text);

// TaskDialog 包装：优先 TaskDialogIndirect（comctl32 v6），失败退 MessageBoxW。
// 返回用户按下的按钮 ID（退化为 MessageBox 时返回 IDOK）。
int TaskDialogWrap(HWND owner, const wchar_t* title, const wchar_t* main_instruction,
                   const wchar_t* content, UINT flags);

}  // namespace fluxphrase::app
