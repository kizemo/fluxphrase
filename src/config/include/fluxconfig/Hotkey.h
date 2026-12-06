#pragma once

// 全局快捷键的解析与格式化（纯逻辑，不依赖 windows.h）。
// 文本形如 "Alt+." / "Ctrl+Shift+K" / "Win+Space"。
// 修饰键位掩码与 Win32 MOD_* 完全一致（Ctrl=0x02 / Alt=0x01 / Shift=0x04 / Win=0x08），
// 调用方可把 spec.modifiers 直接传给 RegisterHotKey。

#include <string>

namespace fluxphrase {
namespace config {

constexpr unsigned int kModAlt = 0x0001;
constexpr unsigned int kModCtrl = 0x0002;
constexpr unsigned int kModShift = 0x0004;
constexpr unsigned int kModWin = 0x0008;

struct HotkeySpec {
  unsigned int modifiers = 0;  // MOD_* 位掩码
  unsigned int vk = 0;         // 虚拟键码（Win32 VK_*）
};

// 默认全局热键：Alt+.
const wchar_t* DefaultHotkeyText();

// 解析热键文本。成功返回 true 并写 *out；空串 / 缺修饰键 / 未知按键 ⇒ false。
bool ParseHotkey(const std::wstring& text, HotkeySpec* out);

// 规格 → 可读文本（"Ctrl+Shift+K"）。未知 vk 返回空串（表示该键不支持）。
std::wstring FormatHotkey(const HotkeySpec& spec);

}  // namespace config
}  // namespace fluxphrase
