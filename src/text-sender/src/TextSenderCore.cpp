#include "fluxtextsender/TextSenderCore.h"

#include <cwctype>

namespace fluxphrase::textsender {

const wchar_t* DegradeReasonName(DegradeReason reason) {
  switch (reason) {
    case DegradeReason::kNone: return L"none";
    case DegradeReason::kEmptyText: return L"empty_text";
    case DegradeReason::kNoTarget: return L"no_target";
    case DegradeReason::kSecureDesktop: return L"secure_desktop";
    case DegradeReason::kTargetElevated: return L"target_elevated";
    case DegradeReason::kTargetElevatedNonTextClipboard: return L"target_elevated_non_text_clipboard";
    case DegradeReason::kTargetElevatedClipboardBusy: return L"target_elevated_clipboard_busy";
    case DegradeReason::kClipboardNonText: return L"clipboard_non_text";
    case DegradeReason::kClipboardBusy: return L"clipboard_busy";
    case DegradeReason::kPasteFailed: return L"paste_failed";
    case DegradeReason::kSendInputFailed: return L"sendinput_failed";
    case DegradeReason::kRemoteSession: return L"remote_session";
  }
  return L"unknown";
}

InjectionPlan PlanInjection(const std::wstring& text, const std::wstring& mode,
                            const ClipboardState& clipboard, const TargetState& target) {
  InjectionPlan plan;
  plan.remote_session = target.remote_session;

  if (text.empty()) {
    plan.reason = DegradeReason::kEmptyText;
    return plan;  // allowed = false
  }
  if (target.secure_desktop) {
    plan.reason = DegradeReason::kSecureDesktop;
    return plan;
  }
  if (!target.valid) {
    plan.reason = DegradeReason::kNoTarget;
    return plan;
  }
  if (target.elevated) {
    // 提权窗口：UIPI 会拦掉合成按键（SendInput）与跨完整性级别的粘贴。
    // 唯一还走得通的路是把文本放进剪贴板、让用户自己按 Ctrl+V。
    if (!clipboard.captured) {
      plan.reason = DegradeReason::kTargetElevatedClipboardBusy;
      return plan;
    }
    if (clipboard.content == ClipboardContent::kTextWithOther ||
        clipboard.content == ClipboardContent::kNonTextOnly) {
      // 剪贴板里有我们还原不回来的格式（图片/文件/HTML…）：写进去就等于毁了用户的剪贴板，
      // 而提权窗口又不能逐字输入（UIPI 会拦）⇒ 只能拒绝，不能假装能上屏。
      plan.reason = DegradeReason::kTargetElevatedNonTextClipboard;
      return plan;
    }
    plan.allowed = true;
    plan.channel = InjectChannel::kClipboardManual;
    plan.reason = DegradeReason::kTargetElevated;
    plan.degraded = true;
    plan.manual_paste = true;
    return plan;
  }

  bool want_sendinput = false;
  if (mode.size() == 9) {
    want_sendinput = true;
    const wchar_t* expected = L"sendinput";
    for (size_t i = 0; i < mode.size(); ++i) {
      if (std::towlower(mode[i]) != expected[i]) { want_sendinput = false; break; }
    }
  }

  if (want_sendinput) {
    plan.allowed = true;
    plan.channel = InjectChannel::kSendInput;
    plan.reason = DegradeReason::kNone;
    return plan;
  }

  // 剪贴板模式
  if (!clipboard.captured) {
    plan.allowed = true;
    plan.channel = InjectChannel::kSendInput;
    plan.reason = DegradeReason::kClipboardBusy;
    plan.degraded = true;
    return plan;
  }
  if (clipboard.content == ClipboardContent::kTextWithOther ||
      clipboard.content == ClipboardContent::kNonTextOnly) {
    // 用户剪贴板里有图片/文件/HTML 等我们不还原的格式 ⇒ 根本不碰剪贴板，改逐字输入。
    plan.allowed = true;
    plan.channel = InjectChannel::kSendInput;
    plan.reason = DegradeReason::kClipboardNonText;
    plan.degraded = true;
    return plan;
  }
  plan.allowed = true;
  plan.channel = InjectChannel::kClipboard;
  plan.reason = DegradeReason::kNone;
  return plan;
}

bool IsElevatedTarget(uint32_t our_rid, bool our_rid_known,
                      uint32_t their_rid, bool their_rid_known,
                      uint32_t medium_rid) {
  if (!their_rid_known) {
    // 读不到目标的级别：保守按提权处理（UIPI 确实会拦）。
    return true;
  }
  if (!our_rid_known) {
    // 本进程级别读不到：拿 Medium 当基准。
    return their_rid > medium_rid;
  }
  // 正常路径：同级不是提权，只有严格更高才是。
  return their_rid > our_rid;
}

std::vector<CodePoint> Utf16ToCodePoints(const std::wstring& text) {
  std::vector<CodePoint> out;
  out.reserve(text.size());
  for (size_t i = 0; i < text.size(); ++i) {
    const wchar_t u = text[i];
    if (u >= 0xD800 && u <= 0xDBFF) {
      if (i + 1 < text.size() && text[i + 1] >= 0xDC00 && text[i + 1] <= 0xDFFF) {
        const char32_t cp = 0x10000 + ((static_cast<char32_t>(u - 0xD800)) << 10) +
                            static_cast<char32_t>(text[i + 1] - 0xDC00);
        out.push_back({cp, true});
        ++i;
      } else {
        out.push_back({static_cast<char32_t>(u), false});  // 孤立高代理项
      }
    } else if (u >= 0xDC00 && u <= 0xDFFF) {
      out.push_back({static_cast<char32_t>(u), false});  // 孤立低代理项
    } else {
      out.push_back({static_cast<char32_t>(u), true});
    }
  }
  return out;
}

std::vector<InputGroup> GroupCodePoints(const std::vector<CodePoint>& code_points,
                                        std::size_t max_units) {
  std::vector<InputGroup> groups;
  if (max_units == 0) max_units = 1;
  InputGroup current;
  for (const CodePoint& cp : code_points) {
    if (!cp.valid) continue;  // 孤立代理项发不出去，直接跳过
    wchar_t units[2] = {0, 0};
    size_t count = 1;
    if (cp.value >= 0x10000) {
      const char32_t v = cp.value - 0x10000;
      units[0] = static_cast<wchar_t>(0xD800 + (v >> 10));
      units[1] = static_cast<wchar_t>(0xDC00 + (v & 0x3FF));
      count = 2;
    } else {
      units[0] = static_cast<wchar_t>(cp.value);
    }
    if (!current.units.empty() && current.units.size() + count > max_units) {
      groups.push_back(current);
      current = InputGroup{};
    }
    for (size_t i = 0; i < count; ++i) current.units.push_back(units[i]);
  }
  if (!current.units.empty()) groups.push_back(current);
  return groups;
}

int ClampSendInputDelayMs(int configured) {
  if (configured < 0) return 0;
  if (configured > 100) return 100;
  return configured;
}

int EstimateTypingDurationMs(const std::vector<CodePoint>& code_points, int delay_per_char_ms) {
  const int delay = ClampSendInputDelayMs(delay_per_char_ms);
  size_t valid = 0;
  for (const CodePoint& cp : code_points) {
    if (cp.valid) ++valid;
  }
  return static_cast<int>(valid) * delay;
}

}  // namespace fluxphrase::textsender
