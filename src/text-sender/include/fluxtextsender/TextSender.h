#pragma once

// text-sender 的 Win32 运行时层（前台探测 / 剪贴板快照与还原 / SendInput 注入）。

#include <string>

#include "fluxtextsender/TextSenderCore.h"

namespace fluxphrase::textsender {

// 一次上屏的结果。
struct SendOutcome {
  bool ok = false;
  InjectChannel channel = InjectChannel::kSendInput;
  DegradeReason reason = DegradeReason::kNone;
  bool degraded = false;       // 偏离了用户选择的通道
  bool manual_paste = false;   // 文本已进剪贴板，等用户自己按 Ctrl+V
  bool remote_session = false; // 会话在远程桌面里（信息位）
  unsigned int elapsed_ms = 0;
  std::wstring target_class;
  std::wstring target_title;
};

// 通道名（ASCII）："clipboard" / "sendinput" / "clipboard-manual"。
const wchar_t* InjectChannelName(InjectChannel channel);

// 探测剪贴板当前内容（只读，不改动剪贴板）。
ClipboardState ProbeClipboard();

// 探测当前前台窗口（有效性 / 提权 / 安全桌面 / 远程桌面会话）。
TargetState ProbeForegroundTarget();

// 上屏到当前前台窗口。
// mode = "clipboard"（默认，走粘贴+还原）或 "sendinput"（逐字输入）。
// sendinput_delay_ms：逐字输入时每个字符的延时（0~100），防输入队列被塞爆掉字。
SendOutcome SendTextToForeground(const std::wstring& text, const std::wstring& mode,
                                 int sendinput_delay_ms);

// 还原「手动粘贴」路径暂存的原剪贴板内容（没有暂存时什么都不做）。
bool RestorePendingClipboard();

}  // namespace fluxphrase::textsender
