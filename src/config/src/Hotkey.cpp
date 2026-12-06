#include "fluxconfig/Hotkey.h"

#include <windows.h>

#include <cstdlib>
#include <string>
#include <vector>

namespace fluxphrase {
namespace config {
namespace {

// 仅 ASCII 大写（键名都是 ASCII，够用且不引 locale）。
std::wstring UpperAscii(const std::wstring& s) {
  std::wstring out = s;
  for (wchar_t& c : out) {
    if (c >= L'a' && c <= L'z') c = static_cast<wchar_t>(c - L'a' + L'A');
  }
  return out;
}

// 修饰键名 → 位掩码；不是修饰键返回 0。
unsigned int ModifierMask(const std::wstring& upper) {
  if (upper == L"CTRL" || upper == L"CONTROL") return kModCtrl;
  if (upper == L"ALT") return kModAlt;
  if (upper == L"SHIFT") return kModShift;
  if (upper == L"WIN" || upper == L"WINDOWS" || upper == L"META") return kModWin;
  return 0;
}

// 主键名 → 虚拟键码；不支持返回 0。
unsigned int KeyCode(const std::wstring& upper) {
  if (upper.size() == 1) {
    const wchar_t c = upper[0];
    if (c >= L'A' && c <= L'Z') return static_cast<unsigned int>(c);
    if (c >= L'0' && c <= L'9') return static_cast<unsigned int>(c);
    switch (c) {
      case L'.': return VK_OEM_PERIOD;
      case L',': return VK_OEM_COMMA;
      case L'/': return VK_OEM_2;
      case L';': return VK_OEM_1;
      case L'\'': return VK_OEM_7;
      case L'[': return VK_OEM_4;
      case L']': return VK_OEM_6;
      case L'\\': return VK_OEM_5;
      case L'-': return VK_OEM_MINUS;
      case L'=': return VK_OEM_PLUS;
      case L'`': return VK_OEM_3;
      default: return 0;
    }
  }
  // F1..F24
  if (upper.size() >= 2 && upper[0] == L'F') {
    bool digits = true;
    for (size_t i = 1; i < upper.size(); ++i) {
      if (upper[i] < L'0' || upper[i] > L'9') {
        digits = false;
        break;
      }
    }
    if (digits) {
      const int n = _wtoi(upper.c_str() + 1);
      if (n >= 1 && n <= 24) return static_cast<unsigned int>(VK_F1 + (n - 1));
    }
  }
  if (upper == L"SPACE") return VK_SPACE;
  if (upper == L"TAB") return VK_TAB;
  if (upper == L"ESC" || upper == L"ESCAPE") return VK_ESCAPE;
  if (upper == L"BACKSPACE" || upper == L"BACK") return VK_BACK;
  if (upper == L"DELETE" || upper == L"DEL") return VK_DELETE;
  if (upper == L"INSERT" || upper == L"INS") return VK_INSERT;
  if (upper == L"HOME") return VK_HOME;
  if (upper == L"END") return VK_END;
  if (upper == L"PAGEUP") return VK_PRIOR;
  if (upper == L"PAGEDOWN") return VK_NEXT;
  if (upper == L"UP") return VK_UP;
  if (upper == L"DOWN") return VK_DOWN;
  if (upper == L"LEFT") return VK_LEFT;
  if (upper == L"RIGHT") return VK_RIGHT;
  return 0;
}

// 主键码 → 文本；不支持返回空串。
std::wstring KeyText(unsigned int vk) {
  if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9')) {
    return std::wstring(1, static_cast<wchar_t>(vk));
  }
  if (vk >= VK_F1 && vk <= VK_F24) {
    return L"F" + std::to_wstring(vk - VK_F1 + 1);
  }
  switch (vk) {
    case VK_OEM_PERIOD: return L".";
    case VK_OEM_COMMA: return L",";
    case VK_OEM_2: return L"/";
    case VK_OEM_1: return L";";
    case VK_OEM_7: return L"'";
    case VK_OEM_4: return L"[";
    case VK_OEM_6: return L"]";
    case VK_OEM_5: return L"\\";
    case VK_OEM_MINUS: return L"-";
    case VK_OEM_PLUS: return L"=";
    case VK_OEM_3: return L"`";
    case VK_SPACE: return L"Space";
    case VK_TAB: return L"Tab";
    case VK_ESCAPE: return L"Esc";
    case VK_BACK: return L"Backspace";
    case VK_DELETE: return L"Delete";
    case VK_INSERT: return L"Insert";
    case VK_HOME: return L"Home";
    case VK_END: return L"End";
    case VK_PRIOR: return L"PageUp";
    case VK_NEXT: return L"PageDown";
    case VK_UP: return L"Up";
    case VK_DOWN: return L"Down";
    case VK_LEFT: return L"Left";
    case VK_RIGHT: return L"Right";
    default: return std::wstring();
  }
}

}  // namespace

const wchar_t* DefaultHotkeyText() { return L"Alt+."; }

bool ParseHotkey(const std::wstring& text, HotkeySpec* out) {
  if (out == nullptr) return false;
  if (text.empty()) return false;

  std::vector<std::wstring> parts;
  std::wstring cur;
  for (wchar_t c : text) {
    if (c == L'+') {
      parts.push_back(cur);
      cur.clear();
    } else {
      cur.push_back(c);
    }
  }
  parts.push_back(cur);
  // 空段（"Ctrl++" / 以 '+' 结尾 / 以 '+' 开头）⇒ 非法。
  for (const std::wstring& p : parts) {
    if (p.empty()) return false;
  }
  // 至少「修饰键 + 主键」两段。
  if (parts.size() < 2) return false;

  unsigned int mods = 0;
  for (size_t i = 0; i + 1 < parts.size(); ++i) {
    const unsigned int m = ModifierMask(UpperAscii(parts[i]));
    if (m == 0) return false;  // 未知修饰键
    mods |= m;
  }
  // 全局热键必须带修饰键，否则会吃掉普通按键。
  if (mods == 0) return false;

  const unsigned int vk = KeyCode(UpperAscii(parts.back()));
  if (vk == 0) return false;

  out->modifiers = mods;
  out->vk = vk;
  return true;
}

std::wstring FormatHotkey(const HotkeySpec& spec) {
  const std::wstring key = KeyText(spec.vk);
  if (key.empty()) return std::wstring();
  std::wstring out;
  if ((spec.modifiers & kModCtrl) != 0) out += L"Ctrl+";
  if ((spec.modifiers & kModAlt) != 0) out += L"Alt+";
  if ((spec.modifiers & kModShift) != 0) out += L"Shift+";
  if ((spec.modifiers & kModWin) != 0) out += L"Win+";
  out += key;
  return out;
}

}  // namespace config
}  // namespace fluxphrase
