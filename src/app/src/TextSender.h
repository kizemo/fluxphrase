#pragma once

#include <string>

namespace fluxphrase::app {

// 上屏（M4 的前置能力）：把 text 注入当前前台窗口。
//
// mode = "clipboard"（默认）：写剪贴板 → Ctrl+V → 还原原文本剪贴板内容。
//   - 剪贴板被其它进程占用、或里面含非文本格式（图片/文件等）时不动剪贴板，
//     自动降级为 SendInput Unicode 逐字输入（产品计划：非文本格式不还原，降级处理）。
// mode = "sendinput"：直接 SendInput Unicode，不碰剪贴板。
//
// 前置条件由调用方保证：焦点已经在宿主窗口上（本函数不负责切换前台）。
// 成功返回 true，*used 写回实际通道（"clipboard" / "sendinput"）。
bool SendTextToForeground(const std::wstring& text, const std::wstring& mode, std::wstring* used);

}  // namespace fluxphrase::app