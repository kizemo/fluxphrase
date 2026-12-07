#pragma once

#include <string>

namespace fluxphrase::app {

// 上屏结果（app 层视角）。
struct SendResult {
  bool ok = false;             // 文本是否已经交给目标窗口
  std::wstring channel;        // "clipboard" / "sendinput" / "clipboard-manual"
  bool degraded = false;       // 是否偏离了用户选择的通道
  bool manual_paste = false;   // 需要用户自己按 Ctrl+V
  std::wstring reason;         // 稳定英文码（与 M4 报告口径一致）
  std::wstring message;        // 给用户看的提示（已本地化）；空 = 无需提示
  unsigned int elapsed_ms = 0;
};

// 把 text 上屏到当前前台窗口。
// mode = "clipboard"（默认：写剪贴板 → Ctrl+V → 还原原文本）或 "sendinput"（逐字输入）。
// sendinput_delay_ms：逐字输入时每字符延时（0~100），防目标应用掉字。
SendResult SendTextToForeground(const std::wstring& text, const std::wstring& mode,
                                 int sendinput_delay_ms);

// 还原「提权窗口 → 手动粘贴」路径暂存的原剪贴板内容（退出前调用）。
bool RestorePendingClipboard();

}  // namespace fluxphrase::app
