#include "fluxtextsender/TextSender.h"

#include <windows.h>

#include <cstring>
#include <cwctype>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace fluxphrase::textsender {
namespace {

// 剪贴板是独占资源：别的进程短暂持有属正常，重试 10 次（约 100ms）。
constexpr int kClipboardOpenAttempts = 10;
constexpr int kClipboardOpenDelayMs = 10;
// 写完剪贴板到发 Ctrl+V 的等待；目标应用消费粘贴的静默期。
constexpr int kWriteToPasteDelayMs = 20;
constexpr int kPasteConsumeDelayMs = 200;
// 延后还原剪贴板的等待。实测 Office 的粘贴消费远慢于按键本身：按下 Ctrl+V
// 后 200ms 就还原，Word 读到的已经是被还原的旧内容，粘上去的是用户原来的
// 剪贴板而不是短语（兼容矩阵实测复现）。改成延后还原，并且只在剪贴板里
// 仍然是我们写的那段文字时才还原。
constexpr int kDeferredRestoreDelayMs = 1500;
// 逐字输入每批的 UTF-16 单元数（SendInput 单次上限内）。
constexpr size_t kMaxUnitsPerBatch = 32;
// 目标窗口完整性级别：Medium(0x2000) / High(0x3000) / System(0x4000)。
constexpr DWORD kMediumIntegrityRid = 0x2000;

bool EqualsIgnoreCase(const std::wstring& value, const wchar_t* expected) {
  size_t i = 0;
  for (; i < value.size(); ++i) {
    if (expected[i] == L'\0') return false;
    if (std::towlower(value[i]) != std::towlower(expected[i])) return false;
  }
  return expected[i] == L'\0';
}

bool OpenClipboardRetry() {
  for (int attempt = 0; attempt < kClipboardOpenAttempts; ++attempt) {
    if (OpenClipboard(nullptr) != FALSE) return true;
    Sleep(kClipboardOpenDelayMs);
  }
  return false;
}

bool IsPlainTextFormat(UINT format) {
  return format == CF_UNICODETEXT || format == CF_TEXT || format == CF_OEMTEXT;
}

std::wstring AnsiToWide(const char* text, UINT codepage) {
  if (text == nullptr || *text == '\0') return std::wstring();
  const int count = MultiByteToWideChar(codepage, 0, text, -1, nullptr, 0);
  if (count <= 1) return std::wstring();
  std::vector<wchar_t> buf(static_cast<size_t>(count));
  MultiByteToWideChar(codepage, 0, text, -1, buf.data(), count);
  return std::wstring(buf.data());
}

std::string WideToAnsi(const std::wstring& text, UINT codepage) {
  if (text.empty()) return std::string();
  const int count = WideCharToMultiByte(codepage, 0, text.c_str(), static_cast<int>(text.size()),
                                        nullptr, 0, nullptr, nullptr);
  if (count <= 0) return std::string();
  std::vector<char> buf(static_cast<size_t>(count) + 1, '\0');
  WideCharToMultiByte(codepage, 0, text.c_str(), static_cast<int>(text.size()), buf.data(), count,
                      nullptr, nullptr);
  return std::string(buf.data());
}

bool ReadClipboardUnicodeText(std::wstring* out) {
  if (out == nullptr) return false;
  if (!IsClipboardFormatAvailable(CF_UNICODETEXT)) return false;
  HANDLE handle = GetClipboardData(CF_UNICODETEXT);
  if (handle == nullptr) return false;
  const auto* text = static_cast<const wchar_t*>(GlobalLock(handle));
  if (text == nullptr) return false;
  out->assign(text);
  GlobalUnlock(handle);
  return true;
}

bool ReadClipboardAnsiText(UINT format, UINT codepage, std::wstring* out) {
  if (out == nullptr) return false;
  if (!IsClipboardFormatAvailable(format)) return false;
  HANDLE handle = GetClipboardData(format);
  if (handle == nullptr) return false;
  const auto* text = static_cast<const char*>(GlobalLock(handle));
  if (text == nullptr) return false;
  *out = AnsiToWide(text, codepage);
  GlobalUnlock(handle);
  return true;
}

bool SetClipboardUnicodeText(const std::wstring& text) {
  const size_t bytes = (text.size() + 1) * sizeof(wchar_t);
  HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, bytes);
  if (mem == nullptr) return false;
  void* dst = GlobalLock(mem);
  if (dst == nullptr) {
    GlobalFree(mem);
    return false;
  }
  std::memcpy(dst, text.c_str(), bytes);
  GlobalUnlock(mem);
  if (SetClipboardData(CF_UNICODETEXT, mem) == nullptr) {
    GlobalFree(mem);  // 成功后所有权归系统，不能再释放
    return false;
  }
  return true;
}

bool SetClipboardAnsiText(UINT format, UINT codepage, const std::wstring& text) {
  const std::string bytes = WideToAnsi(text, codepage);
  HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, bytes.size() + 1);
  if (mem == nullptr) return false;
  void* dst = GlobalLock(mem);
  if (dst == nullptr) {
    GlobalFree(mem);
    return false;
  }
  std::memcpy(dst, bytes.c_str(), bytes.size() + 1);
  GlobalUnlock(mem);
  if (SetClipboardData(format, mem) == nullptr) {
    GlobalFree(mem);
    return false;
  }
  return true;
}

// 暂存的原剪贴板内容（等用户粘贴完或下次注入时还原）。
// pending 状态会被注入线程与延后还原线程同时访问 ⇒ 加锁。
std::mutex g_pending_mutex;
ClipboardState g_pending_clipboard;
// 我们自己写进剪贴板的那段文字。还原前先确认剪贴板里仍是它：若用户在这
// 期间复制了新内容，还原会毁掉用户刚复制的东西。
std::wstring g_pending_injected_text;
bool g_pending_valid = false;

// 剪贴板当前的内容是否仍是我们写进去的那段文字。
bool ClipboardHoldsText(const std::wstring& expected) {
  if (!OpenClipboardRetry()) return false;
  std::wstring current;
  ReadClipboardUnicodeText(&current);
  CloseClipboard();
  return current == expected;
}

// 延后还原剪贴板：目标应用可能几百毫秒后才真正读取剪贴板，
// 立刻还原会让它粘到用户原来的内容而不是短语。
void ScheduleDeferredClipboardRestore() {
  std::thread([]() {
    Sleep(static_cast<DWORD>(kDeferredRestoreDelayMs));
    RestorePendingClipboard();
  }).detach();
}

bool RestoreClipboard(const ClipboardState& snapshot) {
  if (!OpenClipboardRetry()) return false;
  bool ok = EmptyClipboard() != FALSE;
  if (ok && snapshot.has_unicode) ok = SetClipboardUnicodeText(snapshot.unicode_text);
  if (ok && snapshot.has_ansi) ok = SetClipboardAnsiText(CF_TEXT, CP_ACP, snapshot.ansi_text);
  if (ok && snapshot.has_oem) ok = SetClipboardAnsiText(CF_OEMTEXT, CP_OEMCP, snapshot.ansi_text);
  CloseClipboard();
  return ok;
}

bool SendCtrlV() {
  INPUT input[4]{};
  input[0].type = INPUT_KEYBOARD;
  input[0].ki.wVk = VK_CONTROL;
  input[1].type = INPUT_KEYBOARD;
  input[1].ki.wVk = 'V';
  input[2].type = INPUT_KEYBOARD;
  input[2].ki.wVk = 'V';
  input[2].ki.dwFlags = KEYEVENTF_KEYUP;
  input[3].type = INPUT_KEYBOARD;
  input[3].ki.wVk = VK_CONTROL;
  input[3].ki.dwFlags = KEYEVENTF_KEYUP;
  return SendInput(4, input, sizeof(INPUT)) == 4;
}

// 逐字输入：代理对的两个 UTF-16 单元发在同一批里（不跨批拆开），
// 每字符留一点延时，避免目标应用的输入队列被塞爆掉字。
bool TypeUnicodeText(const std::wstring& text, int delay_ms) {
  const std::vector<CodePoint> code_points = Utf16ToCodePoints(text);
  const std::vector<InputGroup> groups = GroupCodePoints(code_points, kMaxUnitsPerBatch);
  const int delay = ClampSendInputDelayMs(delay_ms);
  for (const InputGroup& group : groups) {
    if (group.units.empty()) continue;
    std::vector<INPUT> inputs;
    inputs.reserve(group.units.size() * 2);
    for (wchar_t unit : group.units) {
      INPUT down{};
      down.type = INPUT_KEYBOARD;
      down.ki.wScan = unit;
      down.ki.dwFlags = KEYEVENTF_UNICODE;
      INPUT up = down;
      up.ki.dwFlags = KEYEVENTF_UNICODE | KEYEVENTF_KEYUP;
      inputs.push_back(down);
      inputs.push_back(up);
    }
    const UINT expected = static_cast<UINT>(inputs.size());
    if (SendInput(expected, inputs.data(), sizeof(INPUT)) != expected) return false;
    if (delay > 0) Sleep(static_cast<DWORD>(delay) * static_cast<DWORD>(group.units.size()));
  }
  return true;
}

// 查进程的完整性级别 RID（Medium=0x2000 / High=0x3000 / System=0x4000）。
bool QueryIntegrityRid(HANDLE process, DWORD* out) {
  if (out == nullptr) return false;
  HANDLE token = nullptr;
  if (!OpenProcessToken(process, TOKEN_QUERY, &token)) return false;
  DWORD size = 0;
  GetTokenInformation(token, TokenIntegrityLevel, nullptr, 0, &size);
  if (size == 0) {
    CloseHandle(token);
    return false;
  }
  std::vector<BYTE> buffer(size);
  auto* label = reinterpret_cast<TOKEN_MANDATORY_LABEL*>(buffer.data());
  const bool ok = GetTokenInformation(token, TokenIntegrityLevel, label, size, &size) != FALSE;
  CloseHandle(token);
  if (!ok || label->Label.Sid == nullptr) return false;
  const unsigned char* sid_count = GetSidSubAuthorityCount(label->Label.Sid);
  if (sid_count == nullptr || *sid_count == 0) return false;
  *out = *GetSidSubAuthority(label->Label.Sid, static_cast<DWORD>(*sid_count) - 1);
  return true;
}

bool IsSecureDesktop() {
  wchar_t name[256]{};
  DWORD needed = 0;
  HDESK desk = GetThreadDesktop(GetCurrentThreadId());
  if (desk == nullptr) return false;
  if (!GetUserObjectInformationW(desk, UOI_NAME, name, sizeof(name), &needed)) return false;
  return wcscmp(name, L"Default") != 0;
}

void DescribeWindow(HWND hwnd, std::wstring* class_name, std::wstring* title) {
  if (hwnd == nullptr) return;
  wchar_t cls[256]{};
  if (class_name != nullptr) {
    GetClassNameW(hwnd, cls, static_cast<int>(sizeof(cls) / sizeof(cls[0])));
    class_name->assign(cls);
  }
  if (title != nullptr) {
    const int len = GetWindowTextLengthW(hwnd);
    if (len > 0) {
      std::vector<wchar_t> buf(static_cast<size_t>(len) + 1, L'\0');
      GetWindowTextW(hwnd, buf.data(), len + 1);
      title->assign(buf.data());
    }
  }
}

}  // namespace

const wchar_t* InjectChannelName(InjectChannel channel) {
  switch (channel) {
    case InjectChannel::kClipboard: return L"clipboard";
    case InjectChannel::kSendInput: return L"sendinput";
    case InjectChannel::kClipboardManual: return L"clipboard-manual";
  }
  return L"unknown";
}

ClipboardState ProbeClipboard() {
  ClipboardState state;
  if (!OpenClipboardRetry()) {
    state.captured = false;
    return state;
  }
  state.captured = true;
  bool has_other = false;
  UINT format = EnumClipboardFormats(0);
  while (format != 0) {
    if (format == CF_UNICODETEXT) {
      state.has_unicode = true;
    } else if (format == CF_TEXT) {
      state.has_ansi = true;
    } else if (format == CF_OEMTEXT) {
      state.has_oem = true;
    } else if (format != CF_LOCALE) {
      // CF_LOCALE 只是语言标记，不含内容，可安全忽略；其余（HTML/RTF/位图/文件…）
      // 我们还原不了 ⇒ 归为「非文本」，绝不碰用户的剪贴板。
      has_other = true;
    }
    format = EnumClipboardFormats(format);
  }
  ReadClipboardUnicodeText(&state.unicode_text);
  if (state.has_ansi) ReadClipboardAnsiText(CF_TEXT, CP_ACP, &state.ansi_text);
  if (state.has_oem && state.ansi_text.empty()) {
    ReadClipboardAnsiText(CF_OEMTEXT, CP_OEMCP, &state.ansi_text);
  }
  const bool has_text = state.has_unicode || state.has_ansi || state.has_oem;
  if (has_text) {
    state.content = has_other ? ClipboardContent::kTextWithOther : ClipboardContent::kTextOnly;
  } else {
    state.content = has_other ? ClipboardContent::kNonTextOnly : ClipboardContent::kEmpty;
  }
  CloseClipboard();
  return state;
}

TargetState ProbeForegroundTarget() {
  TargetState state;
  state.secure_desktop = IsSecureDesktop();
  state.remote_session = GetSystemMetrics(SM_REMOTESESSION) != 0;
  HWND foreground = GetForegroundWindow();
  if (foreground == nullptr) return state;
  state.valid = true;

  DWORD pid = 0;
  GetWindowThreadProcessId(foreground, &pid);
  if (pid != 0) {
    DWORD ours = 0;
    // 本进程的真实完整性级别：比较基准必须是它，而不是写死的 Medium。
    const bool ours_known = QueryIntegrityRid(GetCurrentProcess(), &ours);
    // PROCESS_QUERY_INFORMATION 会被更高完整性级别的进程挡住，所以它失败即说明
    // 对方权限更高；拿到句柄后就能读对方的完整性级别做精确比较。
    HANDLE process = OpenProcess(PROCESS_QUERY_INFORMATION, FALSE, pid);
    if (process == nullptr) {
      if (GetLastError() == ERROR_ACCESS_DENIED) {
        // 查不到通常意味着对方权限更高 ⇒ 保守按提权处理（UIPI 会拦）。
        state.elevated = true;
      }
      return state;
    }
    DWORD theirs = 0;
    const bool known = QueryIntegrityRid(process, &theirs);
    CloseHandle(process);
    state.elevated = IsElevatedTarget(ours, ours_known, theirs, known, kMediumIntegrityRid);
  }
  return state;
}

bool RestorePendingClipboard() {
  std::lock_guard<std::mutex> lock(g_pending_mutex);
  if (!g_pending_valid) return false;
  const ClipboardState snapshot = g_pending_clipboard;
  const std::wstring injected = g_pending_injected_text;
  g_pending_valid = false;
  g_pending_injected_text.clear();
  // 剪贴板已被别人改过（用户复制了新内容）⇒ 绝不能还原，那会毁掉用户的新复制。
  if (!ClipboardHoldsText(injected)) return false;
  return RestoreClipboard(snapshot);
}

SendOutcome SendTextToForeground(const std::wstring& text, const std::wstring& mode,
                                 int sendinput_delay_ms) {
  SendOutcome outcome;
  const DWORD started = GetTickCount();

  // 上一次「提权窗口 → 手动粘贴」暂存的内容先还原（用户多半已经粘完了）。
  RestorePendingClipboard();

  if (text.empty()) {
    outcome.reason = DegradeReason::kEmptyText;
    outcome.elapsed_ms = static_cast<unsigned int>(GetTickCount() - started);
    return outcome;
  }

  const TargetState target = ProbeForegroundTarget();
  const ClipboardState clipboard = ProbeClipboard();
  DescribeWindow(GetForegroundWindow(), &outcome.target_class, &outcome.target_title);

  const InjectionPlan plan = PlanInjection(text, mode, clipboard, target);
  outcome.channel = plan.channel;
  outcome.reason = plan.reason;
  outcome.degraded = plan.degraded;
  outcome.manual_paste = plan.manual_paste;
  outcome.remote_session = plan.remote_session;
  if (!plan.allowed) {
    outcome.elapsed_ms = static_cast<unsigned int>(GetTickCount() - started);
    return outcome;
  }

  switch (plan.channel) {
    case InjectChannel::kClipboardManual: {
      if (!OpenClipboardRetry()) {
        outcome.ok = false;
        outcome.reason = DegradeReason::kClipboardBusy;
        break;
      }
      const bool written = EmptyClipboard() != FALSE && SetClipboardUnicodeText(text);
      CloseClipboard();
      if (!written) {
        outcome.ok = false;
        outcome.reason = DegradeReason::kClipboardBusy;
        break;
      }
      {
        std::lock_guard<std::mutex> lock(g_pending_mutex);
        g_pending_clipboard = clipboard;
        g_pending_injected_text = text;
        g_pending_valid = true;
      }
      outcome.ok = true;
      break;
    }
    case InjectChannel::kClipboard: {
      if (!OpenClipboardRetry()) {
        outcome.ok = false;
        outcome.reason = DegradeReason::kClipboardBusy;
        break;
      }
      const bool written = EmptyClipboard() != FALSE && SetClipboardUnicodeText(text);
      CloseClipboard();
      if (!written) {
        outcome.ok = false;
        outcome.reason = DegradeReason::kClipboardBusy;
        break;
      }
      {
        // 先记下「原剪贴板」和「我们写进去的那段文字」，延后还原要用。
        std::lock_guard<std::mutex> lock(g_pending_mutex);
        g_pending_clipboard = clipboard;
        g_pending_injected_text = text;
        g_pending_valid = true;
      }
      Sleep(kWriteToPasteDelayMs);
      if (SendCtrlV()) {
        Sleep(kPasteConsumeDelayMs);
        // 不在这里立刻还原：目标应用可能还没读剪贴板，立刻还原会让它粘到
        // 用户原来的剪贴板内容而不是短语（实测 Word 会粘错）。延后还原。
        ScheduleDeferredClipboardRestore();
        outcome.ok = true;
      } else {
        // 粘贴被拦（UIPI/目标不吃按键）：没有发生粘贴，立刻还原剪贴板，
        // 改逐字输入兜底。
        RestorePendingClipboard();
        if (TypeUnicodeText(text, sendinput_delay_ms)) {
          outcome.ok = true;
          outcome.channel = InjectChannel::kSendInput;
          outcome.degraded = true;
          outcome.reason = DegradeReason::kPasteFailed;
        } else {
          outcome.ok = false;
          outcome.reason = DegradeReason::kPasteFailed;
        }
      }
      break;
    }
    case InjectChannel::kSendInput: {
      if (TypeUnicodeText(text, sendinput_delay_ms)) {
        outcome.ok = true;
      } else {
        outcome.ok = false;
        outcome.reason = DegradeReason::kSendInputFailed;
      }
      break;
    }
  }
  outcome.elapsed_ms = static_cast<unsigned int>(GetTickCount() - started);
  return outcome;
}

}  // namespace fluxphrase::textsender
