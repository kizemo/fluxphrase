# M3 Cupertino UI Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task (inline execution per user preference). Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 把 FluxPhrase 管理器与对话框改造成方案 A（Cupertino 苹果风）无边框卡片 UI，并接线 Alt+. 热键、设置卡、右键菜单，使功能适配新界面。

**Architecture:** 保留 Win32 真控件（SysListView32 / SysTreeView32 / EDIT），不引 WebView2、不引新第三方库、不依赖 dwmapi。布局纯逻辑模块 `fluxmanager::Layout` 扩展为 toolbar/侧栏/底栏几何；新 header-only `fluxui::UiTheme` 提供调色板与绘制 helpers；ManagerWindow 改 WS_POPUP 圆角卡片 + ownerdraw 列表/按钮 + 父窗自绘 chrome；对话框同法卡片化；新增 SettingsDialog；TrayHost 注册 Alt+. 热键并暴露回调；main 接线设置保存（SaveConfig + SetInjectMode + Logger::SetMinLevel 即时生效）。

**Tech Stack:** C++17 / Win32 / comctl32 v6 / MSBuild（flux-phrase.sln）；测试自研 harness（test\harness.h，TEST_CASE/CHECK/CHECK_EQ）；门禁 tools\build-and-test.ps1（绿判据 `== 120 tests, 0 failed ==`）。

**权威设计规格:** `docs\design\ui-proposals-2026-12-05\a-cupertino.html`（780×540 圆角 12 / toolbar 52 / 侧栏 190 / 底栏 34 / 编辑卡 400×452；色值与 MDL2 字形见该文件）。对比度裁决沿用该目录 README §5：白字蓝 #0071E3（4.68:1）可用；#007AFF 仅非文本；次级文字 #6E6E73。

## Global Constraints

- 源文件编码 **UTF-8 with BOM + LF**；MSVC 无 /utf-8；整文件重写后核对首 3 字节 EF BB BF，并 `git --no-pager diff --unified=0` 对照 HEAD 复核（坑 20/37）。
- 构建期间不改同一源文件（坑 39）；链接前清 fluxphrase 进程（坑 36）；换源后 `(Get-Item $src).LastWriteTime = Get-Date`，exe 哈希必须变化否则 BUILD_STALE_ABORT（坑 40）。
- 验收脚本不能并发跑（坑 35）；一律绝对路径（坑 16）；落盘日志用 `pwsh -File script *> log`（坑 27）。
- **M2 已验证修复本体禁止回归**：kMsgDeliverRow=WM_APP+1 双击解耦、PendingLeftButtonUp/SettleMouseGesture 及调用点、WaitForForeground 纯轮询（绝不泵消息）、F15 顺序（交还焦点→隐藏→注入）、WinEvent 宿主跟踪。验收脚本 PASS/FAIL 判据表达式不得放宽；改行定位方式属合法适配。
- 必须保留：窗口类名 `FluxPhraseManagerWindow`、对话框类名 `FluxPhrasePhraseDialog`/`FluxPhraseCategoryDialog`、控件 ID 2001–2005、命令 ID 1003/1101–1105/1201–1203/1301/1001/1002；SysListView32/SysTreeView32/EDIT(2001) 真控件。
- 不静默丢弃：code 字段、拖拽排序、层级分类、Alt+Up/Down、导入导出预留 ID 1001/1002。DragSort.h/.cpp **零改动**。
- 布局测试重写保持总数 **120**；新文件无需改 vcxproj（src\*.cpp/*.h 通配）。
- 无菜单栏、无 Windows 蓝色顶栏、无右上角窗口按钮；Esc 退到托盘（SW_HIDE）；极简苹果风。
- 收口单条本地 commit（仓库无远端，不 push）；不含用户草稿《FluxPhrase-Development-Plan.md》。
- 台账数字一律盘上回读；结论写进本仓库 docs/。

## File Structure

| 文件 | 动作 | 职责 |
|---|---|---|
| `src\manager\include\fluxmanager\Layout.h` | 改 | UiMetrics 新字段集 + ManagerLayout 新矩形（保留 search/tree/list/status/empty_label 旧名） |
| `src\manager\src\Layout.cpp` | 改 | MetricsForDpi 全缩放 + ComputeLayout 新几何 |
| `test\test_layout.cpp` | 改 | 4 测试重写（原名保留），断言新几何 |
| `src\app\src\UiTheme.h` | 新建 | header-only fluxui 调色板 + MakeFont/FillRoundRect/DrawGlyph/DrawLine helpers |
| `src\app\src\UiSupport.h/.cpp` | 改 | SetStatusText 改 SetWindowTextW + InvalidateRect(parent)；CreateUiFont/TaskDialogWrap 不动 |
| `src\app\src\ManagerWindow.h/.cpp` | 改 | 无边框卡片：WS_POPUP/圆角 region/toolbar/侧栏/ownerdraw 列表与按钮/底栏自绘/右键菜单/Esc/拖动；M2 修复函数不动 |
| `src\app\src\PhraseDialog.h/.cpp` | 改 | 卡片化（WS_POPUP 圆角、父窗自绘头/标签/边框/脚、ownerdraw 保存取消）；模态循环/验证逻辑不动 |
| `src\app\src\CategoryDialog.h/.cpp` | 改 | 同上卡片化 |
| `src\app\src\SettingsDialog.h/.cpp` | 新建 | 设置卡：上屏方式/日志级别/热键只读/数据目录只读 + 保存取消 |
| `src\app\src\TrayHost.h/.cpp` | 改 | RegisterHotKey Alt+. + WM_HOTKEY→on_toggle_manager_；kOpenSettings→on_open_settings_；新增两 setter |
| `src\app\src\main.cpp` | 改 | open_settings lambda 接线 host+manager；SetOnToggleManager；kUsage 文案更新 |
| `tools\*.ps1` | 不改判据 | 复跑；行定位适配仅在复跑证实需要时做 |

---

### Task 1: 布局模块 Cupertino 化（TDD，保持 120 计数）

**Files:**
- Modify: `src\manager\include\fluxmanager\Layout.h`
- Modify: `src\manager\src\Layout.cpp`
- Test: `test\test_layout.cpp`

**Interfaces:**
- Consumes: 无（纯逻辑模块）。
- Produces: `fluxmanager::UiMetrics`（新字段见下）、`fluxmanager::ManagerLayout{toolbar,search,settings_button,new_button,sidebar,tree,list,status,empty_label}`、`UiMetrics MetricsForDpi(int dpi)`、`ManagerLayout ComputeLayout(int client_w,int client_h,const UiMetrics& m)`。ManagerWindow 只经 ComputeLayout 消费 search/tree/list/status/empty_label 五个旧名 ⇒ 保留旧名即可编译通过（已 grep 证实 ManagerWindow.cpp 仅 706–708 行调用 MetricsForDpi/ComputeLayout，不直接引用 UiMetrics 字段）。

- [ ] **Step 1（红）: 扩展 Layout.h —— 新增字段与矩形，旧字段暂留**

在 `UiMetrics` 末尾（font_height 之后）追加新字段；在 `ManagerLayout` 追加新矩形。旧字段/旧 ComputeLayout 本步不动，保证门禁编译过、新断言 FAIL：

```cpp
// UiMetrics 追加（旧字段暂留，绿阶段删除）：
  int toolbar_height = 52;
  int toolbar_padding = 14;
  int toolbar_gap = 10;
  int search_width = 300;
  int button_height = 30;
  int button_gap = 8;
  int settings_width = 30;
  int new_width = 76;
  int sidebar_width = 190;
  int sidebar_padding = 8;
  int sidebar_header = 24;
  int bottom_height = 34;
  int bottom_padding = 14;
  int list_row_height = 56;
// tree_min_width 改默认 100（旧 160）；list_min_width 保持 120；search_height 改默认 30（旧 28）。

// ManagerLayout 追加：
  UiRect toolbar;
  UiRect settings_button;
  UiRect new_button;
  UiRect sidebar;
```

- [ ] **Step 2（红）: 重写 test_layout.cpp 4 测试（原名保留）**

```cpp
#include <cstdlib>

#include "fluxmanager/Layout.h"
#include "harness.h"

TEST_CASE(layout_stays_inside_client) {
  const auto m = fluxmanager::MetricsForDpi(96);
  const auto l = fluxmanager::ComputeLayout(900, 600, m);
  CHECK(l.toolbar.left == 0 && l.toolbar.top == 0);
  CHECK(l.toolbar.right == 900 && l.toolbar.bottom == m.toolbar_height);
  CHECK(l.search.left >= m.toolbar_padding);
  CHECK(l.search.right <= l.settings_button.left);      // 搜索与按钮不重叠
  CHECK(l.settings_button.right <= l.new_button.left);
  CHECK(l.new_button.right <= 900 - m.toolbar_padding);
  CHECK(l.sidebar.top == l.toolbar.bottom);
  CHECK(l.tree.right <= l.list.left);                   // 不重叠
  CHECK(l.list.right <= 900);
  CHECK(l.list.bottom <= l.status.top);
  CHECK(l.status.bottom <= 600);
}

TEST_CASE(layout_min_size_keeps_positive_rects) {
  const auto m = fluxmanager::MetricsForDpi(96);
  const auto l = fluxmanager::ComputeLayout(320, 200, m);
  CHECK(l.list.right > l.list.left);
  CHECK(l.tree.right > l.tree.left);
  CHECK(l.empty_label.right > l.empty_label.left);
  CHECK(l.search.right > l.search.left);
  CHECK(l.toolbar.bottom > l.toolbar.top);
}

TEST_CASE(layout_scales_with_dpi) {
  const auto a = fluxmanager::MetricsForDpi(96);
  const auto b = fluxmanager::MetricsForDpi(144);
  CHECK(b.toolbar_height > a.toolbar_height);
  CHECK(b.search_height > a.search_height);
  CHECK(b.bottom_height > a.bottom_height);
  CHECK(b.list_row_height > a.list_row_height);
  CHECK(b.sidebar_width > a.sidebar_width);
}

TEST_CASE(layout_empty_label_centered_in_list) {
  const auto m = fluxmanager::MetricsForDpi(96);
  const auto l = fluxmanager::ComputeLayout(800, 500, m);
  const int list_center = (l.list.left + l.list.right) / 2;
  const int label_center = (l.empty_label.left + l.empty_label.right) / 2;
  CHECK(std::abs(list_center - label_center) <= 2);
}
```

- [ ] **Step 3（红）: 跑门禁确认新断言 FAIL**

Run: `pwsh -File F:\soft\00selfmade\fluxphrase\tools\build-and-test.ps1 *> F:\soft\00selfmade\fluxphrase\build\gate-m3-red.log`
Expected: 编译过；回读日志见 `FAIL` 行（toolbar/sidebar 等新矩形为零值），`== 120 tests, N failed ==` N>0。harness exit 0 ≠ 全绿，必须回读 FAIL 行（坑 40）。

- [ ] **Step 4（绿）: 重写 Layout.h UiMetrics 为新字段集（删旧字段）**

```cpp
struct UiMetrics {
  int dpi = 96;
  int toolbar_height = 52;
  int toolbar_padding = 14;
  int toolbar_gap = 10;
  int search_width = 300;
  int search_height = 30;
  int button_height = 30;
  int button_gap = 8;
  int settings_width = 30;
  int new_width = 76;
  int sidebar_width = 190;
  int sidebar_padding = 8;
  int sidebar_header = 24;
  int bottom_height = 34;
  int bottom_padding = 14;
  int list_row_height = 56;
  int list_min_width = 120;
  int tree_min_width = 100;
};
```

ManagerLayout 最终字段序：`toolbar, search, settings_button, new_button, sidebar, tree, list, status, empty_label`（status 语义＝底栏）。

- [ ] **Step 5（绿）: 重写 Layout.cpp MetricsForDpi + ComputeLayout**

```cpp
UiMetrics MetricsForDpi(int dpi) {
  if (dpi <= 0) dpi = 96;
  UiMetrics m;
  m.dpi = dpi;
  m.toolbar_height = Scale(52, dpi);
  m.toolbar_padding = Scale(14, dpi);
  m.toolbar_gap = Scale(10, dpi);
  m.search_width = Scale(300, dpi);
  m.search_height = Scale(30, dpi);
  m.button_height = Scale(30, dpi);
  m.button_gap = Scale(8, dpi);
  m.settings_width = Scale(30, dpi);
  m.new_width = Scale(76, dpi);
  m.sidebar_width = Scale(190, dpi);
  m.sidebar_padding = Scale(8, dpi);
  m.sidebar_header = Scale(24, dpi);
  m.bottom_height = Scale(34, dpi);
  m.bottom_padding = Scale(14, dpi);
  m.list_row_height = Scale(56, dpi);
  m.list_min_width = Scale(120, dpi);
  m.tree_min_width = Scale(100, dpi);
  return m;
}

ManagerLayout ComputeLayout(int client_w, int client_h, const UiMetrics& m) {
  const int w = std::max(0, client_w);
  const int h = std::max(0, client_h);
  ManagerLayout l;

  // toolbar 顶条。
  l.toolbar.left = 0;
  l.toolbar.top = 0;
  l.toolbar.right = w;
  l.toolbar.bottom = std::min(h, std::max(0, m.toolbar_height));

  const int pad = std::max(0, m.toolbar_padding);
  const int btn_h = std::max(0, m.button_height);
  const int btn_top = std::max(0, (l.toolbar.bottom - btn_h) / 2);

  // 新建按钮右对齐；设置按钮在其左。
  l.new_button.right = std::max(0, w - pad);
  l.new_button.left = std::max(0, l.new_button.right - std::max(0, m.new_width));
  l.new_button.top = btn_top;
  l.new_button.bottom = std::min(l.toolbar.bottom, btn_top + btn_h);

  l.settings_button.right = std::max(0, l.new_button.left - std::max(0, m.button_gap));
  l.settings_button.left = std::max(0, l.settings_button.right - std::max(0, m.settings_width));
  l.settings_button.top = btn_top;
  l.settings_button.bottom = l.new_button.bottom;

  // 搜索框左起，宽夹正，右界不越过设置按钮。
  const int search_h = std::max(0, m.search_height);
  const int search_top = std::max(0, (l.toolbar.bottom - search_h) / 2);
  const int avail = l.settings_button.left - std::max(0, m.toolbar_gap) - pad;
  const int search_w = std::max(0, std::min(std::max(0, m.search_width), avail));
  l.search.left = std::min(pad, w);
  l.search.right = std::min(w, l.search.left + search_w);
  l.search.top = search_top;
  l.search.bottom = std::min(l.toolbar.bottom, search_top + search_h);

  // 底栏。
  l.status.left = 0;
  l.status.right = w;
  l.status.bottom = h;
  l.status.top = std::max(l.toolbar.bottom, h - std::max(0, m.bottom_height));

  // 侧栏：宽 clamp(sidebar_width, tree_min, w - list_min)。
  const int side_w = std::max(std::max(0, m.tree_min_width),
                              std::min(std::max(0, m.sidebar_width),
                                       std::max(0, w - std::max(0, m.list_min_width))));
  l.sidebar.left = 0;
  l.sidebar.top = l.toolbar.bottom;
  l.sidebar.right = std::min(w, side_w);
  l.sidebar.bottom = std::max(l.sidebar.top, l.status.top);

  // 树：侧栏内缩 6，顶＝侧栏顶 + 头高（「分类」头由父窗画）。
  const int inset = Scale(6, m.dpi);
  l.tree.left = std::min(l.sidebar.right, l.sidebar.left + inset);
  l.tree.right = std::max(l.tree.left, l.sidebar.right - inset);
  l.tree.top = std::min(l.sidebar.bottom, l.sidebar.top + std::max(0, m.sidebar_header));
  l.tree.bottom = l.sidebar.bottom;

  // 列表：侧栏右 → 客户区右，toolbar 下 → 底栏上。
  l.list.left = std::min(w, l.sidebar.right);
  l.list.top = l.toolbar.bottom;
  l.list.right = w;
  l.list.bottom = std::max(l.list.top, l.status.top);

  // 空态标签居中于列表。
  const int list_w = std::max(0, l.list.width());
  const int list_h = std::max(0, l.list.height());
  const int label_w = std::min(list_w, Scale(320, m.dpi));
  const int label_h = std::min(list_h, std::max(m.list_row_height, m.search_height));
  l.empty_label.left = l.list.left + (list_w - label_w) / 2;
  l.empty_label.right = l.empty_label.left + label_w;
  l.empty_label.top = l.list.top + (list_h - label_h) / 2;
  l.empty_label.bottom = l.empty_label.top + label_h;
  return l;
}
```

- [ ] **Step 6（绿）: 跑门禁确认 120 全绿**

Run: `pwsh -File F:\soft\00selfmade\fluxphrase\tools\build-and-test.ps1 *> F:\soft\00selfmade\fluxphrase\build\gate-m3-t1.log`
Expected: 回读日志 `== 120 tests, 0 failed ==`。ManagerWindow 仍编译（只消费旧矩形名）。

- [ ] **Step 7: 编码/行尾复核**

核对三文件首 3 字节 EF BB BF、LF 行尾；`git --no-pager diff --unified=0 -- src/manager test/test_layout.cpp` 确认只改预期行。

---

### Task 2: UiTheme.h 新建 + UiSupport 改造

**Files:**
- Create: `src\app\src\UiTheme.h`
- Modify: `src\app\src\UiSupport.cpp`（SetStatusText）

**Interfaces:**
- Produces: `namespace fluxui` 调色板常量（COLORREF）＋ `HFONT MakeFont(int dpi,int logical_px,int weight,const wchar_t* face)`、`void FillRoundRect(HDC,const RECT&,int radius,COLORREF)`、`void DrawGlyph(HDC,HFONT,const wchar_t*,const RECT&,COLORREF,UINT fmt)`、`void DrawLine(HDC,int x1,int y1,int x2,int y2,COLORREF)`。`fluxphrase::app::SetStatusText(HWND,const std::wstring&)` 语义改为写隐藏 STATIC 文本＋invalidate 父窗。

- [ ] **Step 1: 新建 UiTheme.h（header-only，UTF-8 BOM + LF）**

```cpp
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
```

- [ ] **Step 2: UiSupport.cpp SetStatusText 替换**

旧（SB_SETTEXTW）→ 新：

```cpp
void SetStatusText(HWND status, const std::wstring& text) {
  if (status == nullptr) return;
  SetWindowTextW(status, text.c_str());
  HWND parent = GetParent(status);
  if (parent != nullptr) InvalidateRect(parent, nullptr, FALSE);
}
```

`#include <commctrl.h>` 保留（TaskDialogWrap 仍用）。CreateUiFont/TaskDialogWrap 不动。

- [ ] **Step 3: 门禁复跑（编译 + 120 绿）**

Run: `pwsh -File F:\soft\00selfmade\fluxphrase\tools\build-and-test.ps1 *> F:\soft\00selfmade\fluxphrase\build\gate-m3-t2.log`
Expected: `== 120 tests, 0 failed ==`；exe 哈希变化（坑 40）。

---

### Task 3: ManagerWindow 无边框卡片化

**Files:**
- Modify: `src\app\src\ManagerWindow.h`
- Modify: `src\app\src\ManagerWindow.cpp`（1451 行；编辑前按段重读：offset=1 limit=509 / offset=751 limit=400 / offset=1151 limit=123；510–750 与 1274–1451 已在上下文摘要）

**Interfaces:**
- Consumes: Task 1 `ComputeLayout`/`UiMetrics`；Task 2 `fluxui::*`、`SetStatusText`。
- Produces: 新 public `bool ToggleVisible(HINSTANCE,std::wstring* error)`、`void SetOnOpenSettings(std::function<void()>)`、`int dpi() const`。命令 ID 1401＝设置。控件 ID 2001–2005 保留（2005 改隐藏 STATIC）。

**禁止回归（一律不动）:** kMsgDeliverRow 双击解耦、PendingLeftButtonUp/SettleMouseGesture、WaitForForeground 纯轮询、F15 顺序、WinEvent 宿主跟踪、DragSort 全部调用点、WM_GETMINMAXINFO 360×240、Alt+Up/Down 排序、拖拽消息几何（OnListBeginDrag/OnTreeBeginDrag/OnDragMouseMove/OnDragButtonUp/EndDragCapture）。

- [ ] **Step 1: ManagerWindow.h 增成员与 public 方法**

```cpp
// public 追加：
  bool ToggleVisible(HINSTANCE instance, std::wstring* error);
  void SetOnOpenSettings(std::function<void()> fn) { on_open_settings_ = std::move(fn); }
  int dpi() const { return dpi_; }

// private 追加（方法）：
  void PaintChrome(HWND hwnd, HDC dc);          // toolbar/侧栏头/底栏/分隔线
  void DrawListItem(LPDRAWITEMSTRUCT dis);      // ownerdraw 行
  void DrawButton(LPDRAWITEMSTRUCT dis);        // ownerdraw 按钮
  LRESULT TreeCustomDraw(NMTVCUSTOMDRAW* cd);   // 树选中圆角蓝底 + 计数
  void ShowListContextMenu(POINT screen_pt);
  void ShowTreeContextMenu(POINT screen_pt);
  void RebuildRegion();                          // 圆角 region
  static bool IsForegroundOf(HWND hwnd);
  static LRESULT CALLBACK SearchSubclassProc(HWND, UINT, WPARAM, LPARAM);
  static LRESULT CALLBACK ButtonSubclassProc(HWND, UINT, WPARAM, LPARAM);

// private 追加（成员）：
  std::function<void()> on_open_settings_;
  fluxmanager::ManagerLayout layout_;            // 缓存供 paint/hittest
  std::map<int64_t, int> tree_counts_;           // 分类计数（RefreshTree 填）
  HFONT list_text_font_ = nullptr;               // 14px
  HFONT meta_font_ = nullptr;                    // 11px
  HFONT button_font_ = nullptr;                  // 13px semibold
  HFONT sidebar_header_font_ = nullptr;          // 11px semibold
  HFONT search_icon_font_ = nullptr;             // MDL2 14
  HFONT gear_icon_font_ = nullptr;               // MDL2 16
  HFONT plus_icon_font_ = nullptr;               // MDL2 12
  HBRUSH bg_brush_ = nullptr;                    // #F5F5F7
  WNDPROC search_proc_ = nullptr;
  WNDPROC button_proc_ = nullptr;
  HWND settings_btn_ = nullptr;
  HWND new_btn_ = nullptr;
```

`#include <functional>`、`#include <map>`、`#include "fluxmanager/Layout.h"`、`#include "UiTheme.h"` 按需补。析构释放新字体/画刷、还原 search/button 子类化。

- [ ] **Step 2: 窗口类与 Show() 卡片化**

- 类样式加 `CS_DROPSHADOW`；`wc.hbrBackground = bg_brush_`（CreateSolidBrush(fluxui::kWindowBg)，成员持有）。
- 创建样式 `WS_POPUP | WS_CLIPCHILDREN`（去 WS_OVERLAPPEDWINDOW/caption/thickframe）。
- 客户尺寸 780×540 按 dpi 缩放；`SPI_GETWORKAREA` 工作区居中。
- 创建后 `RebuildRegion()`：`SetWindowRgn(hwnd_, CreateRoundRectRgn(0,0,w+1,h+1,Scale(12),Scale(12)), TRUE)`；region 交窗口所有，勿 DeleteObject。WM_SIZE/WM_DPICHANGED 重建。
- `ToggleVisible`：可见且 `IsForegroundOf(hwnd_)` ⇒ SW_HIDE；否则 Show。`IsForegroundOf`＝`GetForegroundWindow()==hwnd_`。

- [ ] **Step 3: CreateChildren() 改造**

- search EDIT(2001)：去 WS_EX_CLIENTEDGE；自身 SetWindowRgn 圆角 8；`EM_SETMARGINS` 左 Scale(30)；cue banner `L"搜索短语"`；子类化 SearchSubclassProc（WM_PAINT 后叠加放大镜 E721 #6E6E73；Esc→父窗 SW_HIDE）。
- 设置按钮(1401)/新建按钮(1101)：BS_OWNERDRAW，子类化 ButtonSubclassProc（Esc→hide）。
- tree(2002)：去 HASLINES/LINESATROOT，留 HASBUTTONS|SHOWSELALWAYS；`TVM_SETBKCOLOR` #ECECF1；`TVM_SETITEMHEIGHT` Scale(30)；去 CLIENTEDGE。
- list(2003)：`LVS_REPORT | LVS_NOCOLUMNHEADER | LVS_OWNERDRAWFIXED | LVS_SHOWSELALWAYS | LVS_SINGLESEL`＋FULLROWSELECT|DOUBLEBUFFER；单列全宽（Layout 时 ListView_SetColumnWidth）；去 CLIENTEDGE。
- empty(2004) STATIC：文案 `L"暂无短语：点右上角『新建』添加，或用右键菜单导入。"`（len≥10）。
- status(2005)：改隐藏 STATIC（WS_CHILD，不 WS_VISIBLE），文本经 SetStatusText 写；底栏由父窗 PaintChrome 画。
- 撤 BuildMenu/SetMenu 调用。

- [ ] **Step 4: ApplyFont + Layout()**

- ApplyFont：font_（CreateUiFont 9pt）给 search/tree/empty；新字体成员按 Task 2 MakeFont 创建；list 用 list_text_font_/meta_font_（ownerdraw 内选）。
- Layout()：`layout_ = ComputeLayout(...)`；MoveWindow search/tree/list/empty/status/settings_btn/new_btn 按新矩形；`ListView_SetColumnWidth(list_, 0, layout_.list.width())`；RebuildRegion。

- [ ] **Step 5: HandleMessage 新增/修改**

新增 case（代码见下）；删除 WM_INITMENUPOPUP/OnInitMenuPopup/BuildMenu 相关；OnSearchChanged 内 GetMenu/EnableMenuItem/DrawMenuBar 段整块删除。

```cpp
// WM_NCHITTEST：toolbar 空白可拖动。
case WM_NCHITTEST: {
  LRESULT hit = DefWindowProcW(hwnd, msg, wp, lp);
  POINT pt = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
  ScreenToClient(hwnd, &pt);
  if (PtInRect(&layout_.toolbar, pt) &&
      ChildWindowFromPoint(hwnd, pt) == hwnd) {
    return HTCAPTION;
  }
  return hit;
}

// WM_MEASUREITEM：列表行高。
case WM_MEASUREITEM: {
  auto* mis = reinterpret_cast<MEASUREITEMSTRUCT*>(lp);
  if (mis->CtlType == ODT_LISTVIEW) {
    mis->itemHeight = fluxmanager::MetricsForDpi(dpi_).list_row_height;
    return TRUE;
  }
  break;
}

// WM_DRAWITEM：列表行 / 按钮。
case WM_DRAWITEM: {
  auto* dis = reinterpret_cast<DRAWITEMSTRUCT*>(lp);
  if (dis->CtlType == ODT_LISTVIEW) { DrawListItem(dis); return TRUE; }
  if (dis->CtlType == ODT_BUTTON) { DrawButton(dis); return TRUE; }
  break;
}

// WM_PAINT：父窗 chrome。
case WM_PAINT: {
  PAINTSTRUCT ps;
  HDC dc = BeginPaint(hwnd, &ps);
  PaintChrome(hwnd, dc);
  EndPaint(hwnd, &ps);
  return 0;
}
```

WM_NOTIFY 追加：tree `NM_CUSTOMDRAW`→TreeCustomDraw；tree `NM_RCLICK`→ShowTreeContextMenu；list `NM_RCLICK`→ShowListContextMenu。WM_COMMAND 追加 `case 1401: if (on_open_settings_) on_open_settings_(); return 0;`（1003 退出、1001/1002 预留保留）。列表 VK_DELETE→1103。

- [ ] **Step 6: DrawListItem（ownerdraw 行）**

```cpp
void ManagerWindow::DrawListItem(LPDRAWITEMSTRUCT dis) {
  if (dis->itemID == static_cast<UINT>(-1)) return;
  HDC dc = dis->hDC;
  RECT rc = dis->rcItem;
  const bool selected = (dis->itemState & ODS_SELECTED) != 0;
  HBRUSH bg = CreateSolidBrush(selected ? fluxui::kSelection : fluxui::kWindowBg);
  FillRect(dc, &rc, bg);
  DeleteObject(bg);
  fluxui::DrawLine(dc, rc.left, rc.bottom - 1, rc.right, rc.bottom - 1, fluxui::kRowDivider);

  wchar_t text[4096];
  ListView_GetItemText(list_, static_cast<int>(dis->itemID), 0, text, 4096);
  // 换行→空格，单行省略。
  for (wchar_t* p = text; *p; ++p) if (*p == L'\n' || *p == L'\r') *p = L' ';
  const int pad = fluxmanager::MetricsForDpi(dpi_).bottom_padding;
  RECT tr = {rc.left + pad, rc.top + Scale(8, dpi_), rc.right - pad, rc.top + Scale(30, dpi_)};
  HGDIOBJ of = SelectObject(dc, list_text_font_);
  SetTextColor(dc, fluxui::kTextPrimary);
  SetBkMode(dc, TRANSPARENT);
  DrawTextW(dc, text, -1, &tr, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
  SelectObject(dc, of);

  const int chars = static_cast<int>(wcslen(text));
  wchar_t meta[128];
  if (selected) {
    swprintf_s(meta, L"%d 字 · 双击或 Enter 上屏", chars);
  } else {
    swprintf_s(meta, L"%d 字", chars);
  }
  RECT mr = {rc.left + pad, rc.bottom - Scale(22, dpi_), rc.right - pad, rc.bottom - Scale(4, dpi_)};
  of = SelectObject(dc, meta_font_);
  SetTextColor(dc, fluxui::kTextSecondary);
  DrawTextW(dc, meta, -1, &mr, DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);
  SelectObject(dc, of);
  // 不画焦点虚线。
}
```

（Scale 为 ManagerWindow.cpp 内既有静态 helper；若无则用 `MulDiv(v,dpi_,96)`。）

- [ ] **Step 7: DrawButton + PaintChrome + TreeCustomDraw**

```cpp
void ManagerWindow::DrawButton(LPDRAWITEMSTRUCT dis) {
  HDC dc = dis->hDC;
  RECT rc = dis->rcItem;
  const bool pressed = (dis->itemState & ODS_SELECTED) != 0;
  if (dis->CtlID == 1101) {  // 新建：蓝底白字 + 加号
    fluxui::FillRoundRect(dc, rc, Scale(7, dpi_), fluxui::kAccent);
    RECT gr = {rc.left + Scale(10, dpi_), rc.top, rc.left + Scale(26, dpi_), rc.bottom};
    fluxui::DrawGlyph(dc, plus_icon_font_, fluxui::kGlyphPlus, gr, RGB(255,255,255));
    RECT tr = {rc.left + Scale(26, dpi_), rc.top, rc.right - Scale(6, dpi_), rc.bottom};
    HGDIOBJ of = SelectObject(dc, button_font_);
    SetTextColor(dc, RGB(255,255,255)); SetBkMode(dc, TRANSPARENT);
    DrawTextW(dc, L"新建", -1, &tr, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    SelectObject(dc, of);
  } else {  // 设置：透明底齿轮
    fluxui::FillRoundRect(dc, rc, Scale(7, dpi_), pressed ? fluxui::kSelection : fluxui::kWindowBg);
    fluxui::DrawGlyph(dc, gear_icon_font_, fluxui::kGlyphGear, rc, fluxui::kIconGray);
  }
}

void ManagerWindow::PaintChrome(HWND hwnd, HDC dc) {
  RECT client; GetClientRect(hwnd, &client);
  // 背景。
  HBRUSH bg = CreateSolidBrush(fluxui::kWindowBg);
  FillRect(dc, &client, bg); DeleteObject(bg);
  // 侧栏底。
  RECT side = layout_.sidebar;
  HBRUSH sb = CreateSolidBrush(fluxui::kSidebarBg);
  FillRect(dc, &side, sb); DeleteObject(sb);
  fluxui::DrawLine(dc, side.right - 1, side.top, side.right - 1, side.bottom, fluxui::kSidebarEdge);
  // 侧栏头「分类」。
  RECT hr = {side.left + Scale(14, dpi_), side.top, side.right - Scale(8, dpi_), side.top + layout_.sidebar_header};
  HGDIOBJ of = SelectObject(dc, sidebar_header_font_);
  SetTextColor(dc, fluxui::kTextSecondary); SetBkMode(dc, TRANSPARENT);
  DrawTextW(dc, L"分类", -1, &hr, DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);
  SelectObject(dc, of);
  // toolbar 下边线。
  fluxui::DrawLine(dc, 0, layout_.toolbar.bottom - 1, client.right, layout_.toolbar.bottom - 1, fluxui::kDivider);
  // 底栏。
  RECT bottom = layout_.status;
  fluxui::DrawLine(dc, 0, bottom.top, client.right, bottom.top, fluxui::kDivider);
  const int bp = layout_.bottom_padding;
  RECT hint = {bp, bottom.top, client.right / 2, bottom.bottom};
  of = SelectObject(dc, meta_font_);
  SetTextColor(dc, fluxui::kTextSecondary);
  DrawTextW(dc, L"↑↓ 选择 · Enter 上屏 · Esc 收起 · Alt+. 唤起/隐藏", -1, &hint,
            DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);
  wchar_t status_text[512]; GetWindowTextW(status_, status_text, 512);
  RECT sr = {client.right / 2, bottom.top, client.right - bp, bottom.bottom};
  DrawTextW(dc, status_text, -1, &sr, DT_SINGLELINE | DT_VCENTER | DT_RIGHT | DT_NOPREFIX);
  SelectObject(dc, of);
}

LRESULT ManagerWindow::TreeCustomDraw(NMTVCUSTOMDRAW* cd) {
  switch (cd->nmcd.dwDrawStage) {
    case CDDS_PREPAINT: return CDRF_NOTIFYITEMDRAW;
    case CDDS_ITEMPREPAINT: {
      const bool selected = (cd->nmcd.uItemState & CDIS_SELECTED) != 0;
      if (selected) {
        cd->clrText = RGB(255, 255, 255);
        cd->clrTextBk = fluxui::kAccent;
      } else {
        cd->clrText = fluxui::kTextPrimary;
        cd->clrTextBk = fluxui::kSidebarBg;
      }
      return CDRF_NEWFONT | CDRF_NOTIFYPOSTPAINT;
    }
    case CDDS_ITEMPOSTPAINT: {
      // 右对齐计数。
      const auto id = static_cast<int64_t>(cd->nmcd.lItemlParam);
      auto it = tree_counts_.find(id);
      if (it != tree_counts_.end()) {
        wchar_t buf[32]; swprintf_s(buf, L"%d", it->second);
        RECT rc = cd->nmcd.rc;
        rc.right -= Scale(8, dpi_);
        const bool selected = (cd->nmcd.uItemState & CDIS_SELECTED) != 0;
        HGDIOBJ of = SelectObject(cd->nmcd.hdc, meta_font_);
        SetTextColor(cd->nmcd.hdc, selected ? fluxui::kCountOnAccent : fluxui::kTextSecondary);
        SetBkMode(cd->nmcd.hdc, TRANSPARENT);
        DrawTextW(cd->nmcd.hdc, buf, -1, &rc, DT_SINGLELINE | DT_VCENTER | DT_RIGHT | DT_NOPREFIX);
        SelectObject(cd->nmcd.hdc, of);
      }
      return CDRF_DODEFAULT;
    }
  }
  return CDRF_DODEFAULT;
}
```

选中圆角蓝底：ITEMPREPAINT 设 clrTextBk 后树自身填矩形；圆角可在 ITEMPOSTPAINT 用 FillRoundRect 覆盖选中项背景再重绘文本（若复跑观感需要）。先按上表实现，验收复跑裁决。

- [ ] **Step 8: RefreshTree 计数 + RefreshList 去 code 列**

- RefreshTree：扫描 library 填 `tree_counts_`：根(-1)=总短语数、0=默认分类直属数、各分类=直属短语数。树节点文本保持纯分类名（探针文本断言兼容）。
- RefreshList：删除 subitem1=code 写入；lParam=id 保持；单列。

- [ ] **Step 9: 右键菜单（替代菜单栏）**

```cpp
void ManagerWindow::ShowListContextMenu(POINT pt) {
  int row = /* 命中行，ListView_HitTest */;
  HMENU menu = CreatePopupMenu();
  if (row >= 0) {
    AppendMenuW(menu, MF_STRING, 1102, L"编辑短语");
    AppendMenuW(menu, MF_STRING, 1103, L"删除短语");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    const bool search = IsSearchActive();
    AppendMenuW(menu, MF_STRING | (search ? MF_GRAYED : 0), 1104, L"上移");
    AppendMenuW(menu, MF_STRING | (search ? MF_GRAYED : 0), 1105, L"下移");
  } else {
    AppendMenuW(menu, MF_STRING, 1101, L"新建短语");
  }
  SetForegroundWindow(hwnd_);
  TrackPopupMenuEx(menu, TPM_RIGHTBUTTON, pt.x, pt.y, hwnd_, nullptr);
  DestroyMenu(menu);
}
// ShowTreeContextMenu 同法：1201 新建分类 / 1202 重命名 / 1203 删除；id<=0 灰 1202/1203。
```

NM_RCLICK 先选中命中节点/行再弹菜单。BuildMenu/SetMenu/WM_INITMENUPOPUP/OnInitMenuPopup 撤除；1001/1002 case 保留预留。

- [ ] **Step 10: 门禁 + 编码复核**

Run 门禁，Expected `== 120 tests, 0 failed ==`；exe 哈希变化；BOM/LF 复核；diff 对照 HEAD 确认 M2 修复函数零改动。

---

### Task 4: PhraseDialog / CategoryDialog 卡片化

**Files:**
- Modify: `src\app\src\PhraseDialog.cpp`（439 行）、`CategoryDialog.cpp`（419 行）；.h 签名不动。

**Interfaces:**
- Consumes: fluxui helpers。
- Produces: 同类名/同模态循环/同验证逻辑；视觉卡片化。IDOK/IDCANCEL 不变；PhraseDialog 内容 EN_CHANGE 3001→invalidate 计数；CategoryDialog ID 3005/3006/3004。

- [ ] **Step 1: PhraseDialog 卡片**

客户 400×~486；WS_POPUP 无 caption；圆角 region 12；父窗自绘头 h46（「编辑短语」/「新建短语」14px semibold 居中＋下边 1px #E8E8ED）；标签父窗画 11px semibold #6E6E73；字段去 CLIENTEDGE 平铺＋父窗画 1px #D9D9DE 边框：分类 combo h32→内容多行 h158→计数「N 字」右对齐→编码 h32；error STATIC 红保留；脚 h56 上边线＋BS_OWNERDRAW 取消（白底边 #D2D2D7）/保存（#0071E3 白 semibold）右对齐 gap10。ContentSubclassProc(SetWindowSubclass)/模态循环 IsDialogMessageW/WM_CLOSE 取消全不变。

- [ ] **Step 2: CategoryDialog 卡片**

420×~250 同法：名称 h32＋上级 combo h32（editing 禁用）；验证/重名确认逻辑不动。

- [ ] **Step 3: 门禁复跑**

Expected `== 120 tests, 0 failed ==`；exe 哈希变化。

---

### Task 5: SettingsDialog 新建

**Files:**
- Create: `src\app\src\SettingsDialog.h`、`src\app\src\SettingsDialog.cpp`（通配 vcxproj 自动纳入）

**Interfaces:**
- Consumes: `fluxphrase::config::Config`/`LogLevel`/`LogLevelName`；fluxui helpers。
- Produces:

```cpp
namespace fluxphrase::app {
struct SettingsDialogResult {
  bool accepted = false;
  std::wstring inject_mode;                 // "clipboard" / "sendinput"
  fluxphrase::config::LogLevel log_level = fluxphrase::config::LogLevel::kError;
};
bool ShowSettingsDialog(HWND owner, int dpi, const fluxphrase::config::Config& cfg,
                        const std::wstring& data_dir, SettingsDialogResult* out);
}
```

- [ ] **Step 1: 实现 SettingsDialog.cpp**

类名 `FluxPhraseSettingsDialog`；卡 ~420×320 圆角 12 WS_POPUP；上屏方式 combo（clipboard=剪贴板粘贴 / sendinput=逐字输入）、日志级别 combo（debug/info/warn/error）、热键只读 `Alt+.`、数据目录只读；保存/取消 ownerdraw；同 PhraseDialog 模态模式（IsDialogMessageW 循环、WM_CLOSE=取消、Esc=取消）。保存填 out->accepted=true + inject_mode + log_level（按 combo 选择映射 LogLevel）。应用责任在 main（本对话框不写盘）。

- [ ] **Step 2: 门禁复跑**

Expected `== 120 tests, 0 failed ==`；exe 哈希变化。

---

### Task 6: TrayHost 热键 + 回调 + main 接线

**Files:**
- Modify: `src\app\src\TrayHost.h/.cpp`、`src\app\src\main.cpp`

**Interfaces:**
- Consumes: ManagerWindow::ToggleVisible/dpi/SetOnOpenSettings；SettingsDialog；config::SaveConfig；logging::Logger::SetMinLevel。
- Produces: TrayHost `SetOnToggleManager`/`SetOnOpenSettings`；Alt+. 全局热键。

- [ ] **Step 1: TrayHost.h 增 setter 与成员**

```cpp
  void SetOnToggleManager(std::function<void()> fn) { on_toggle_manager_ = std::move(fn); }
  void SetOnOpenSettings(std::function<void()> fn) { on_open_settings_ = std::move(fn); }
// private:
  std::function<void()> on_toggle_manager_;
  std::function<void()> on_open_settings_;
```

- [ ] **Step 2: TrayHost.cpp**

- Start：tray_.Add 成功后 `RegisterHotKey(hwnd_, 1, MOD_ALT, VK_OEM_PERIOD);`（失败非致命，忽略返回值）。
- HandleMessage：`if (msg == WM_HOTKEY && wp == 1) { if (on_toggle_manager_) on_toggle_manager_(); return 0; }`
- kOpenSettings 分支（cpp:92 空操作）→ `else if (cmd == static_cast<int>(fluxphrase::tray::MenuCommand::kOpenSettings)) { if (on_open_settings_) on_open_settings_(); }`
- WM_DESTROY：`UnregisterHotKey(hwnd_, 1);`（析构 DestroyWindow 前亦调用，幂等）。

- [ ] **Step 3: main.cpp 接线**

`#include "SettingsDialog.h"`。manager.SetInjectMode 后：

```cpp
  auto open_settings = [&]() {
    app::SettingsDialogResult res;
    const std::wstring dir = opts.data_dir.empty() ? config::DefaultConfigDir() : opts.data_dir;
    if (!app::ShowSettingsDialog(manager.hwnd(), manager.dpi(), cfg, dir, &res)) return;
    cfg.inject_mode = res.inject_mode;
    cfg.log_level = res.log_level;
    if (!cfg_path.empty()) config::SaveConfig(cfg_path, cfg);
    manager.SetInjectMode(cfg.inject_mode);
    logging::Level parsed = logging::Level::kError;
    if (logging::ParseLevel(config::LogLevelName(cfg.log_level), &parsed)) logger.SetMinLevel(parsed);
  };
  manager.SetOnOpenSettings(open_settings);
  host.SetOnOpenSettings(open_settings);
  host.SetOnToggleManager([&manager]() {
    std::wstring e;
    manager.ToggleVisible(GetModuleHandleW(nullptr), &e);
  });
```

kUsage 第 33 行「改配置需重启生效」→「设置卡保存后即时生效」。

- [ ] **Step 4: 门禁复跑**

Expected `== 120 tests, 0 failed ==`；exe 哈希变化。

---

### Task 7: 全量验收复跑

**Files:** 不改判据；行定位适配仅在复跑证实需要时做（M2 先例）。

- [ ] **Step 1: 门禁** `tools\build-and-test.ps1` → `== 120 tests, 0 failed ==`。
- [ ] **Step 2: m2-window-probe** 各参数复跑（调用清单届时读 M2 台账 §21.20 与 tools 脚本）。重点：-ExpectStatusHex（2005 改 STATIC 后 WM_GETTEXT 必返文本，应更稳）；树节点纯名文本断言；拖拽插入线在 OWNERDRAWFIXED 下是否仍绘（LVINSERTMARK）——若失效属合法适配，改行定位/画线方式但判据表达式不放宽。
- [ ] **Step 3: input-verify** 去表头后 RowCenters/ClickTitleBar 复跑（ClickTitleBar=(left+80,top+10) 落 toolbar→HTCAPTION，单击无拖动仍只激活；RowHeight=LVM_GETITEMSPACING 对 OWNERDRAWFIXED 返回 WM_MEASUREITEM 高度）。FG_TRACE 区分真红/环境红（坑 41）；验收前最小化全部抢前台窗口。
- [ ] **Step 4: m1-acceptance + pack-smoke** 复跑。
- [ ] **Step 5: 双臂判别**（预热 + 12 轮）若 M2 台账要求则复跑；减法 diff 对照。

所有日志 `*>` 落盘 build\；回读 FAIL_ROUNDS/PASS 行，不信任 exit 0。

---

### Task 8: exe 装机实测 + Default 桌面截图取证

- [ ] **Step 1: 构建 Release exe**（门禁已产出 build\Release\FluxPhrase.exe；哈希盘上回读）。
- [ ] **Step 2: 装机实测**：启动 exe（--data-dir 自造夹具），验证 toolbar/侧栏/列表/底栏/新建/设置/编辑卡/Esc 收托盘/Alt+. 唤起/右键菜单/拖拽/上屏。
- [ ] **Step 3: 截图取证**：先确认 Default 桌面（GetThreadDesktop + GetUserObjectInformationW；影刀虚拟桌面禁用）；PrintWindow(hwnd,hdc,2) 抓主窗/编辑卡/设置卡。本模型无图像输入 ⇒ 目检走 mcode-tools 多模态理解（运行前先 load mcode-tools-master）或交用户目检。
- [ ] **Step 4: 证据落盘** reports\m3\；台账记录哈希/字节/桌面名。

---

### Task 9: 收口

- [ ] **Step 1: handoff-m3** `docs\handoff-m3-cupertino-ui-2026-12-05.md`（背景/目标/进度/下阶段 + 已验证·推断·未验证 + 证据路径 + 本轮工具坑；正文自带完整内容，数字盘上回读）。
- [ ] **Step 2: 台账** `.superpowers\sdd\plan-m3-cupertino-ui-2026-12-05\progress.md` 收口节盘上回读复核。
- [ ] **Step 3: 单条本地 commit**（含 13 设计文件 + 计划 + 台账 + src + handoff；不含用户草稿《FluxPhrase-Development-Plan.md》；不 push）。
- [ ] **Step 4: 回答正文给一句话接力 prompt**（只给全路径指针，不复述 handoff）。

---

## Self-Review

**1. Spec coverage:** 分类（侧栏树+计数）✓ Task 3；短语列表（ownerdraw 单列）✓ Task 3；编辑界面保存/取消 ✓ Task 4；＋新建 ✓ Task 3(1101)；设置按钮 ✓ Task 3(1401)+Task 5；无菜单栏/蓝顶栏/窗口按钮 ✓ Task 3(WS_POPUP+撤菜单)；Esc 退托盘 ✓ Task 3/6；极简苹果风 ✓ Task 2/3/4；Alt+. ✓ Task 6；功能适配（右键菜单/拖拽/排序/上屏/设置即时生效）✓ Task 3/6/7。

**2. Placeholder scan:** 无 TBD/TODO；Task 3 Step 9 树菜单「同法」已给 ID 与灰化规则，执行时按列表菜单代码镜像实现（代码块在 Step 9 给出列表完整代码，树菜单 ID/规则明确）。Task 8 目检通道明确（mcode-tools 或用户）。

**3. Type consistency:** UiMetrics/ManagerLayout 字段名 Task 1 定义、Task 3 消费一致；fluxui helper 签名 Task 2 定义、Task 3/4/5 消费一致；SettingsDialogResult/ShowSettingsDialog 签名 Task 5 定义、Task 6 消费一致；TrayHost setter Task 6 定义与 main 接线一致；ToggleVisible/dpi/SetOnOpenSettings Task 3 定义、Task 6 消费一致。

---

# 第二批需求（2026-12-06 用户追加，M3b 批次）

用户追加 5 条需求：①适当缩小窗口宽度，左右栏宽度均减小；②弹窗位置靠近输入宿主的输入框；③默认用 `Alt + .` 作全局快捷键；④设置里可修改全局快捷键；⑤全局热键与其他软件冲突时要有提醒。

本批只增不改既有判据：Task 1–9 的验收表达式一律不动；单测计数由 `120` 增至 `128`（净增 8：hotkey 7 + layout 1），属计数更新而非放宽。

### Task 10: 窗口收窄（左右栏同时减小）

**裁决：** 窗口默认尺寸 780×540 → **660×540** 逻辑 px；侧栏 190 → **150**；搜索框 300 → **260**；列表最小宽 120 → **110**；树最小宽 100 → **90**。默认尺寸常量落 `fluxmanager::Layout.h`（`kManagerDefaultWidth/kManagerDefaultHeight`），app 与测试共用，避免两处写死。

- [x] `Layout.h/ Layout.cpp` 度量同步
- [x] `test_layout` 新增 `layout_default_width_splits_sidebar_and_list`（断言 sidebar=150、list.left=150、list.width=660-150、660<780）

### Task 11: 弹窗锚定到输入宿主的输入框

**裁决：** 锚点优先取 `GetGUIThreadInfo` 的 `rcCaret`（真光标，客户区坐标 → `ClientToScreen` 转换）；拿不到则用焦点控件矩形下沿；窗口贴锚点下方 8px（按 DPI 缩放），下方放不下翻到光标上方，最后夹回工作区；无宿主回落到工作区居中。既有宿主识别机制（`ResolveHostWindow`/`IsOwnProcessWindow`/`NoteExternalForeground`）不动。

- [x] `ManagerWindow` 新增 `ComputeAnchorPoint` / `PlaceWindowNearAnchor`，建窗与复用两条路径都调用
- [x] 底栏提示文案动态化（显示当前生效热键）

### Task 12: 全局热键可配置 + 冲突提醒

**裁决：** 热键文本存既有 `config::Config::hotkey` 字段（默认 `Alt+.`，不改 yaml 协议）；新增 `fluxconfig::Hotkey.h/.cpp`（`ParseHotkey`/`FormatHotkey`/`DefaultHotkeyText`，修饰键顺序归一化为 Ctrl+Alt+Shift+Win）；`TrayHost` 增 `ApplyHotkey`/`TestHotkey`/`HotkeyStatus`；冲突判定用临时 ID(99) 真注册再注销（避开同线程重复注册的假冲突），正式 ID 仍为 1；设置卡 3103 改为「可聚焦 + ES_READONLY + 子类化捕获」，捕获到合法组合立即探测冲突，非法/冲突红字提示并**阻止保存**。

**冲突提醒三处：** ①设置卡内红字（捕获时即时 + 保存时拦截）②启动时托盘气泡 + 日志 ③设置保存后换键失败时 MessageBox + 气泡；冲突时原热键保持不变。

- [x] `Hotkey.h/.cpp` + `test/test_hotkey.cpp`（7 例）
- [x] `TrayHost` 改造 + `TrayIcon::Notify` 气泡
- [x] `SettingsDialog` 热键捕获控件 + 警示条（客户区 420×364 → 420×402）
- [x] `main` 接线：`cfg.hotkey` → TrayHost；启动冲突提醒；保存后即时换键

### Task 13: 验收与收口

- [x] 门禁 `tools\build-and-test.ps1` → `== 128 tests, 0 failed ==`
- [x] Task 7 串行验收复跑（`build\run-m3-t7-accept.ps1`，exe 指纹闸门同步为本批产物）
- [x] 装机实测 `build\m3-t9-verify.ps1`（真宿主 + 真键鼠 + 几何/像素判据）：窗口尺寸、弹窗锚点、热键捕获、冲突拦截、启动冲突
- [ ] 台账追加 + `docs\handoff-m3b-2026-12-06.md` + 单条本地 commit（不 push）

**M3b 新增工具坑：**
- `SetWindowSubclass`/`RemoveWindowSubclass` 回调签名必须是 `LRESULT CALLBACK (HWND,UINT,WPARAM,LPARAM,UINT_PTR,DWORD_PTR)`，写成 `void CALLBACK` 会同时触发 C2562 与 C2664。
- 同线程重复注册同一组合会返回 `ERROR_HOTKEY_ALREADY_REGISTERED`(1409) ⇒ 冲突探测必须换 ID 并用完即注销。
- `GUITHREADINFO.rcCaret` 是焦点控件客户区坐标 ⇒ 需 `ClientToScreen`；自绘控件无真光标时 rcCaret 为空 ⇒ 退回焦点控件矩形。
- 注册了全局热键后该组合会被系统吞掉 ⇒ 冲突负控必须「先捕获进输入框，再由外部进程抢占」，否则捕获动作本身收不到按键。
- 桌面日历（YXCalendar）会弹窗抢前台，把输入验证变成环境红 ⇒ 验收前最小化（与既有 msedge/chrome/EXCEL 同一套卫生处理）。

## M3b 缺陷修复与复跑（2026-12-06）

### 缺陷 A（产品本体）：捕获占位符态被静默接受，设置卡被误关

**现象：** 设置卡里热键框停在占位符「按下组合键…」时点「保存」，卡片直接关闭并沿用旧热键；设计裁决是「非法/冲突 ⇒ 红字提示并不关闭卡片」。

**根因：** `TryAccept()` 用 `state->hotkey_text != state->seed_hotkey` 判断「用户改过没有」。捕获刚开始时 `hotkey_text` 仍是 seed 值、字段文本却已是占位符 ⇒ 被误判成「没改」⇒ 直接 `accepted = true` + `done = true`。**保存入口并没有无条件销毁窗口**（模态循环 `while (!state.done)` 只在 `done` 时退出），真正的 bug 是「非法态被当成合法态」。

**修法（`src/app/src/SettingsDialog.cpp`）：**
- 状态新增 `bool hotkey_dirty`：捕获已开始、尚未拿到合法组合时为 true。
- `WM_LBUTTONDOWN`（进入捕获）置 `hotkey_dirty = true`；捕获到合法组合时置回 false。
- `TryAccept()` 开头新增拦截：`hotkey_capturing || hotkey_dirty` ⇒ 红字「热键还没设置好：请按下组合键，或按 Esc 放弃本次修改」+ 焦点回热键框 + **直接 return（不设 `accepted`/`done`，卡片不关）**。
- 捕获态按 Esc：退出捕获、字段恢复为上一次的合法值、清掉警示，**卡片不关**（再按一次 Esc 才由父窗口按「取消」关卡）⇒ 用户改的其它项不会因热键未设完而被迫丢弃。

### 取证脚本修正（`build/m3-t9-verify.ps1`，scratch，不入库）

- 新增判据 `dirty_hotkey_blocks_save` / `dirty_hotkey_warning_shown` / `dirty_hotkey_field_unchanged`：占位符态点「保存」必须红字且卡片保持打开（直接验缺陷 A 的修法）。
- `new_hotkey_controls_manager` 判据从「按完快捷键管理器必须隐藏」改为「按快捷键前后可见性必须翻转」：管理器失焦自隐藏与快捷键切换会互相抵消，单点断言无鉴别力。
- 冲突用例不再写死 `Ctrl+Alt+F9`（本机被系统占用，按键根本送不到目标控件），改为**候选组合探测**：依次 `RegisterHotKey` + 立即注销 `Ctrl+Alt+Y/B/G/U/J`，取第一个空闲组合做捕获与抢占。
- 冲突拦截按「先捕获进输入框 → 外部进程抢占该组合 → 再点保存」执行；红字判据用 `conflict_red > 200 && conflict_red > clean_red * 5`（干净卡片本身有 46 个红像素，不能用绝对值下限）。

**M3b 补充工具坑：**
- PowerShell 会把 `$null` 传成空串给 string 形参 ⇒ `FindWindowW("", title)` 找不到窗口；须用 C# helper 传真 null。
- 跨进程 `GetWindowText` 对 EDIT/STATIC 控件返回空串 ⇒ 必须用 `SendMessage(hwnd, WM_GETTEXT, ...)` 取文本。
- `Start-Process -WindowStyle Hidden` 会让子进程首次 `ShowWindow` 被隐藏 ⇒ 要显示窗体的宿主进程不能用 Hidden。
- `keybd_event` 合成 F1–F12 需要 `KEYEVENTF_EXTENDEDKEY (0x0001)`。
- 本机 DPI=168（175%）：660×540 逻辑 px ⇒ 实测 1155×945 物理 px（几何判据按物理像素写）。
- 本机 `Ctrl+Alt+F9` 已被占用 ⇒ 冲突用例必须用候选组合探测，不能写死组合键。
