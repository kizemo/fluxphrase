#pragma once

// Cupertino 调色板与绘制 helpers（方案 A）。header-only，只被 app 使用。
// 色值权威来源：docs/design/ui-proposals-2026-12-05/a-cupertino.html。

#include <windows.h>

#include <commctrl.h>

#include <cmath>
#include <cwchar>

namespace fluxui {

constexpr COLORREF kWindowBg      = RGB(0xF5, 0xF5, 0xF7);
constexpr COLORREF kSidebarBg     = RGB(0xEC, 0xEC, 0xF1);
constexpr COLORREF kSearchBg      = RGB(0xE9, 0xE9, 0xEE);
constexpr COLORREF kAccent        = RGB(0x00, 0x71, 0xE3);  // 白字 4.68:1
constexpr COLORREF kAccentSoft    = RGB(0xE6, 0xF0, 0xFE);  // 选中项浅蓝底（配主文字，可读）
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

// 把 rc 内「上下各内缩 inset、带 radius 圆角的矩形」以外的部分（上下留白带 + 四角楔形）
// 全用 bg 填掉，剩下的就是一颗内缩圆角胶囊。
// 用于「原生控件已经把整块区域涂成实心矩形」的场合（treeview 选中条）：
// 不接管绘制主体、不碰命中测试，只做边角蒙版 ⇒ 风险远低于 CDRF_SKIPDEFAULT 全自绘。
// 注意：in 之外的整条横带也必须蒙，否则胶囊上下会残留两条直边、看起来像角被「切」掉。
inline void MaskInsetRounded(HDC dc, const RECT& rc, int inset, int radius, COLORREF bg) {
  if (inset < 0) return;
  const RECT in{rc.left, rc.top + inset, rc.right, rc.bottom - inset};
  const int w = in.right - in.left;
  const int h = in.bottom - in.top;
  const int r = radius;
  if (w <= 0 || h <= 0) return;
  HBRUSH br = CreateSolidBrush(bg);
  HGDIOBJ ob = SelectObject(dc, br);
  if (inset > 0) {
    const RECT top{rc.left, rc.top, rc.right, rc.top + inset};
    const RECT bot{rc.left, rc.bottom - inset, rc.right, rc.bottom};
    FillRect(dc, &top, br);
    FillRect(dc, &bot, br);
  }
  if (r > 0 && w > 2 * r && h > 2 * r) {
    for (int i = 0; i < r; ++i) {
      const double dy = static_cast<double>(r) - 0.5 - i;  // 行中心到圆心纵向距离
      double sq = static_cast<double>(r) * r - dy * dy;
      if (sq < 0.0) sq = 0.0;
      const int cut = r - static_cast<int>(std::sqrt(sq) + 0.5);  // 本行需蒙掉的宽度
      if (cut <= 0) continue;
      const RECT top_l{in.left, in.top + i, in.left + cut, in.top + i + 1};
      const RECT top_r{in.right - cut, in.top + i, in.right, in.top + i + 1};
      const RECT bot_l{in.left, in.bottom - 1 - i, in.left + cut, in.bottom - i};
      const RECT bot_r{in.right - cut, in.bottom - 1 - i, in.right, in.bottom - i};
      FillRect(dc, &top_l, br);
      FillRect(dc, &top_r, br);
      FillRect(dc, &bot_l, br);
      FillRect(dc, &bot_r, br);
    }
  }
  SelectObject(dc, ob);
  DeleteObject(br);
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

// 逻辑像素缩放（与 fluxmanager::MetricsForDpi 同口径：四舍五入到整像素）。
inline int UiScale(int value, int dpi) {
  if (dpi <= 0) dpi = 96;
  return (value * dpi + 48) / 96;
}

// 组合框自绘件：白底 + 1px hairline 圆角边框（规格 a-cupertino.html .select）。
inline void DrawSelectFrame(HDC dc, const RECT& rc, int radius, COLORREF fill,
                            COLORREF border) {
  HBRUSH br = CreateSolidBrush(fill);
  HPEN pen = CreatePen(PS_SOLID, 1, border);
  HGDIOBJ ob = SelectObject(dc, br);
  HGDIOBJ op = SelectObject(dc, pen);
  RoundRect(dc, rc.left, rc.top, rc.right - 1, rc.bottom - 1, radius * 2, radius * 2);
  SelectObject(dc, ob);
  SelectObject(dc, op);
  DeleteObject(br);
  DeleteObject(pen);
}

// 组合框右侧 chevron（V 形，规格 .select svg path "m4 6 4 4 4-4"）。
inline void DrawChevron(HDC dc, const RECT& rc, COLORREF color) {
  const int w = rc.right - rc.left;
  const int h = rc.bottom - rc.top;
  if (w <= 2 || h <= 2) return;
  const int cx = rc.left + w / 2;
  const int cy = rc.top + h / 2;
  const int half = w / 2;
  const int drop = h / 2;
  HPEN pen = CreatePen(PS_SOLID, 1, color);
  HGDIOBJ op = SelectObject(dc, pen);
  MoveToEx(dc, cx - half, cy - drop, nullptr);
  LineTo(dc, cx, cy + drop);
  LineTo(dc, cx + half, cy - drop);
  SelectObject(dc, op);
  DeleteObject(pen);
}

// 组合框 WM_DRAWITEM 统一处理：关闭态画 select 外观（白底 + 当前项文字），
// 下拉列表项画浅蓝底主文字（选中）/ 白底主文字。返回 true 表示已绘制。
// 注意：① CBS_HASSTRINGS 下 itemData 不是字符串指针，文字一律走 CB_GETLBTEXT；
//       ② CBS_OWNERDRAWFIXED 的关闭态重绘也会带 itemID >= 0（且 rcItem 与列表首项同形），
//         判「是否展开」必须用 CB_GETDROPPEDSTATE，不能靠 itemID 或 ComboLBox 探测。
inline bool HandleComboDrawItem(const DRAWITEMSTRUCT* dis, HFONT font, int dpi,
                                 bool enabled) {
  if (dis == nullptr || dis->CtlType != ODT_COMBOBOX) return false;
  const HWND combo = dis->hwndItem;
  const int radius = UiScale(7, dpi);
  const int sel = static_cast<int>(SendMessageW(combo, CB_GETCURSEL, 0, 0));
  const bool dropped =
      SendMessageW(combo, CB_GETDROPPEDSTATE, 0, 0) != 0;
  const bool closed = static_cast<int>(dis->itemID) < 0 || !dropped;
  if (closed) {
    const RECT rc = dis->rcItem;
    DrawSelectFrame(dis->hDC, rc, radius, RGB(255, 255, 255), kFieldBorder);
    wchar_t text[256]{};
    if (sel >= 0) {
      SendMessageW(combo, CB_GETLBTEXT, static_cast<WPARAM>(sel),
                   reinterpret_cast<LPARAM>(text));
    }
    RECT tr = rc;
    tr.left += UiScale(10, dpi);
    tr.right -= UiScale(26, dpi);
    HGDIOBJ of = SelectObject(dis->hDC, font);
    SetBkMode(dis->hDC, TRANSPARENT);
    SetTextColor(dis->hDC, enabled ? kTextPrimary : kTextSecondary);
    DrawTextW(dis->hDC, text, -1, &tr,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
    SelectObject(dis->hDC, of);
    // 不自绘 chevron：原生下拉箭头已在右侧，再画一个会重复且被 item 高度拉成畸形 V。
    return true;
  }
  const RECT ir = dis->rcItem;
  const bool selected = static_cast<int>(dis->itemID) == sel ||
                        (dis->itemState & ODS_SELECTED) != 0;
  HBRUSH br = CreateSolidBrush(selected ? kAccentSoft : RGB(255, 255, 255));
  FillRect(dis->hDC, &ir, br);
  DeleteObject(br);
  wchar_t item_text[256]{};
  SendMessageW(combo, CB_GETLBTEXT, static_cast<WPARAM>(dis->itemID),
               reinterpret_cast<LPARAM>(item_text));
  RECT tr = ir;
  tr.left += UiScale(8, dpi);
  HGDIOBJ of = SelectObject(dis->hDC, font);
  SetBkMode(dis->hDC, TRANSPARENT);
  SetTextColor(dis->hDC, enabled ? kTextPrimary : kTextSecondary);
  DrawTextW(dis->hDC, item_text, -1, &tr,
            DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
  SelectObject(dis->hDC, of);
  return true;
}

}  // namespace fluxui
