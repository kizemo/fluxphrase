#pragma once

// Cupertino 调色板与绘制 helpers（方案 A）。header-only，只被 app 使用。
// 色值权威来源：docs/design/ui-proposals-2026-12-05/a-cupertino.html。

#include <windows.h>

#include <cwchar>

namespace fluxui {

constexpr COLORREF kWindowBg      = RGB(0xF5, 0xF5, 0xF7);
constexpr COLORREF kSidebarBg     = RGB(0xEC, 0xEC, 0xF1);
constexpr COLORREF kSearchBg      = RGB(0xE9, 0xE9, 0xEE);
constexpr COLORREF kAccent        = RGB(0x00, 0x71, 0xE3);  // 白字 4.68:1
constexpr COLORREF kSelection     = RGB(0xE8, 0xE8, 0xED);
constexpr COLORREF kTextPrimary   = RGB(0x1D, 0x1D, 0x1F);
constexpr COLORREF kTextSecondary = RGB(0x6E, 0x6E, 0x73);
constexpr COLORREF kDivider       = RGB(0xE2, 0xE2, 0xE7);
constexpr COLORREF kSidebarEdge   = RGB(0xE0, 0xE0, 0xE5);
constexpr COLORREF kRowDivider    = RGB(0xF0, 0xF0, 0xF3);
constexpr COLORREF kFieldBorder   = RGB(0xD9, 0xD9, 0xDE);
constexpr COLORREF kCancelBorder  = RGB(0xD2, 0xD2, 0xD7);
constexpr COLORREF kIconGray      = RGB(0x3C, 0x3C, 0x43);
constexpr COLORREF kCountOnAccent = RGB(217, 234, 251);
constexpr COLORREF kError         = RGB(0xD7, 0x00, 0x15);

// Segoe MDL2 Assets 字形。
constexpr wchar_t kGlyphSearch[] = L"\uE721";
constexpr wchar_t kGlyphGear[]   = L"\uE713";
constexpr wchar_t kGlyphPlus[]   = L"\uE710";

// logical_px = 96dpi 下的逻辑像素高；按目标 dpi 缩放。face 默认雅黑。
inline HFONT MakeFont(int dpi, int logical_px, int weight = FW_NORMAL,
                      const wchar_t* face = L"Microsoft YaHei UI") {
  if (dpi <= 0) dpi = 96;
  LOGFONTW lf{};
  lf.lfHeight = -MulDiv(logical_px, dpi, 96);
  lf.lfWeight = weight;
  lf.lfCharSet = DEFAULT_CHARSET;
  lf.lfQuality = CLEARTYPE_QUALITY;
  std::wcsncpy(lf.lfFaceName, face, LF_FACESIZE - 1);
  lf.lfFaceName[LF_FACESIZE - 1] = L'\0';
  return CreateFontIndirectW(&lf);
}

inline void FillRoundRect(HDC dc, const RECT& rc, int radius, COLORREF color) {
  if (rc.right <= rc.left || rc.bottom <= rc.top) return;
  HBRUSH br = CreateSolidBrush(color);
  HPEN pen = CreatePen(PS_SOLID, 1, color);
  HGDIOBJ ob = SelectObject(dc, br);
  HGDIOBJ op = SelectObject(dc, pen);
  RoundRect(dc, rc.left, rc.top, rc.right, rc.bottom, radius * 2, radius * 2);
  SelectObject(dc, ob);
  SelectObject(dc, op);
  DeleteObject(br);
  DeleteObject(pen);
}

inline void DrawGlyph(HDC dc, HFONT font, const wchar_t* glyph, const RECT& rc,
                      COLORREF color,
                      UINT fmt = DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX) {
  HGDIOBJ of = SelectObject(dc, font);
  SetTextColor(dc, color);
  SetBkMode(dc, TRANSPARENT);
  RECT r = rc;
  DrawTextW(dc, glyph, -1, &r, fmt);
  SelectObject(dc, of);
}

inline void DrawLine(HDC dc, int x1, int y1, int x2, int y2, COLORREF color) {
  HPEN pen = CreatePen(PS_SOLID, 1, color);
  HGDIOBJ op = SelectObject(dc, pen);
  MoveToEx(dc, x1, y1, nullptr);
  LineTo(dc, x2, y2);
  SelectObject(dc, op);
  DeleteObject(pen);
}

}  // namespace fluxui
