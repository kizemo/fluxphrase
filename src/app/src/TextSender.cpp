#include "TextSender.h"

#include <windows.h>

#include <cstring>
#include <cwctype>
#include <string>
#include <vector>

namespace fluxphrase::app {
namespace {

// 剪贴板里只允许出现这些格式才走「粘贴 + 还原」：其余格式（图片/文件/HTML 等）
// 我们不保证能还原，宁可不碰，直接降级成模拟键入。
struct ClipboardSnapshot {
  bool has_text = false;
  bool has_other = false;
  std::wstring text;
};

bool EqualsIgnoreCase(const std::wstring& value, const wchar_t* expected) {
  size_t i = 0;
  for (; i < value.size(); ++i) {
    if (expected[i] == L'\0') return false;
    if (std::towlower(value[i]) != std::towlower(expected[i])) return false;
  }
  return expected[i] == L'\0';
}

bool IsTextFormat(UINT format) {
  return format == CF_UNICODETEXT || format == CF_TEXT || format == CF_OEMTEXT ||
         format == CF_LOCALE;
}

// 剪贴板是独占资源：别的进程短暂持有属正常，重试 10 次（约 100ms）。
bool OpenClipboardRetry() {
  for (int attempt = 0; attempt < 10; ++attempt) {
    if (OpenClipboard(nullptr) != FALSE) return true;
    Sleep(10);
  }
  return false;
}

bool CaptureClipboard(ClipboardSnapshot* out) {
  if (out == nullptr) return false;
  if (!OpenClipboardRetry()) return false;
  UINT format = EnumClipboardFormats(0);
  while (format != 0) {
    if (!IsTextFormat(format)) out->has_other = true;
    format = EnumClipboardFormats(format);
  }
  if (IsClipboardFormatAvailable(CF_UNICODETEXT)) {
    HANDLE handle = GetClipboardData(CF_UNICODETEXT);
    if (handle != nullptr) {
      const auto* text = static_cast<const wchar_t*>(GlobalLock(handle));
      if (text != nullptr) {
        out->text.assign(text);
        out->has_text = true;
        GlobalUnlock(handle);
      }
    }
  }
  CloseClipboard();
  return true;
}

bool WriteClipboardText(const std::wstring& text) {
  if (!OpenClipboardRetry()) return false;
  if (!EmptyClipboard()) {
    CloseClipboard();
    return false;
  }
  const size_t bytes = (text.size() + 1) * sizeof(wchar_t);
  HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, bytes);
  if (mem == nullptr) {
    CloseClipboard();
    return false;
  }
  void* dst = GlobalLock(mem);
  if (dst == nullptr) {
    GlobalFree(mem);
    CloseClipboard();
    return false;
  }
  std::memcpy(dst, text.c_str(), bytes);
  GlobalUnlock(mem);
  if (SetClipboardData(CF_UNICODETEXT, mem) == nullptr) {
    GlobalFree(mem);  // 成功后所有权归系统，不能再释放
    CloseClipboard();
    return false;
  }
  CloseClipboard();
  return true;
}

void RestoreClipboard(const ClipboardSnapshot& snapshot) {
  // 调用方已确认捕获时没有非文本格式，这里只需还原文本（或留空）。
  if (!OpenClipboardRetry()) return;
  EmptyClipboard();
  if (snapshot.has_text) {
    const size_t bytes = (snapshot.text.size() + 1) * sizeof(wchar_t);
    HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (mem != nullptr) {
      void* dst = GlobalLock(mem);
      if (dst != nullptr) {
        std::memcpy(dst, snapshot.text.c_str(), bytes);
        GlobalUnlock(mem);
        if (SetClipboardData(CF_UNICODETEXT, mem) == nullptr) GlobalFree(mem);
      } else {
        GlobalFree(mem);
      }
    }
  }
  CloseClipboard();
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

bool TypeUnicodeText(const std::wstring& text) {
  size_t sent = 0;
  while (sent < text.size()) {
    INPUT batch[64]{};
    UINT count = 0;
    while (sent < text.size() && count + 2 <= 64) {
      const wchar_t ch = text[sent++];
      batch[count].type = INPUT_KEYBOARD;
      batch[count].ki.wScan = ch;
      batch[count].ki.dwFlags = KEYEVENTF_UNICODE;
      ++count;
      batch[count] = batch[count - 1];
      batch[count].ki.dwFlags = KEYEVENTF_UNICODE | KEYEVENTF_KEYUP;
      ++count;
    }
    if (SendInput(count, batch, sizeof(INPUT)) != count) return false;
    Sleep(1);
  }
  return true;
}

}  // namespace

bool SendTextToForeground(const std::wstring& text, const std::wstring& mode,
                          std::wstring* used) {
  if (text.empty()) return false;

  if (!EqualsIgnoreCase(mode, L"sendinput")) {
    ClipboardSnapshot snapshot;
    const bool captured = CaptureClipboard(&snapshot);
    if (captured && !snapshot.has_other && WriteClipboardText(text)) {
      Sleep(20);  // 让剪贴板写完，再发 Ctrl+V
      if (SendCtrlV()) {
        // 目标应用异步处理 WM_PASTE：先留出消费时间再还原，否则可能把旧内容粘回去。
        Sleep(200);
        RestoreClipboard(snapshot);
        if (used != nullptr) *used = L"clipboard";
        return true;
      }
      RestoreClipboard(snapshot);
    }
  } else {
  }

  if (!TypeUnicodeText(text)) return false;
  if (used != nullptr) *used = L"sendinput";
  return true;
}

}  // namespace fluxphrase::app