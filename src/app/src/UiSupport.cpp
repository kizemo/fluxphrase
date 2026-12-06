#include "UiSupport.h"

#include <commctrl.h>

#include <cwchar>

namespace fluxphrase::app {

HFONT CreateUiFont(int dpi) {
  if (dpi <= 0) dpi = 96;
  NONCLIENTMETRICSW ncm{};
  ncm.cbSize = sizeof(ncm);
  LOGFONTW lf{};
  if (SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0)) {
    lf = ncm.lfMessageFont;
  } else {
    lf.lfWeight = FW_NORMAL;
    lf.lfCharSet = DEFAULT_CHARSET;
    std::wcsncpy(lf.lfFaceName, L"Segoe UI", LF_FACESIZE - 1);
    lf.lfFaceName[LF_FACESIZE - 1] = L'\0';
  }
  // SPI 给的是系统 DPI 的字高；按目标 dpi 以 9pt 重算，WM_DPICHANGED 后才会真的变化。
  lf.lfHeight = -MulDiv(9, dpi, 72);
  return CreateFontIndirectW(&lf);
}

void SetStatusText(HWND status, const std::wstring& text) {
  if (status == nullptr) return;
  SetWindowTextW(status, text.c_str());
  HWND parent = GetParent(status);
  if (parent != nullptr) InvalidateRect(parent, nullptr, FALSE);
}

int TaskDialogWrap(HWND owner, const wchar_t* title, const wchar_t* main_instruction,
                   const wchar_t* content, UINT flags) {
  TASKDIALOGCONFIG cfg{};
  cfg.cbSize = sizeof(cfg);
  cfg.hwndParent = owner;
  cfg.dwFlags = flags;
  cfg.pszWindowTitle = title;
  cfg.pszMainInstruction = main_instruction;
  cfg.pszContent = content;
  int pressed = 0;
  if (SUCCEEDED(TaskDialogIndirect(&cfg, &pressed, nullptr, nullptr))) return pressed;
  MessageBoxW(owner, content != nullptr ? content : main_instruction,
              title != nullptr ? title : L"FluxPhrase", MB_OK | MB_ICONINFORMATION);
  return IDOK;
}

}  // namespace fluxphrase::app
