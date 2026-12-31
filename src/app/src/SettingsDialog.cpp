#include "fluxconfig/I18n.h"
#include "SettingsDialog.h"

#include <bcrypt.h>
#include <commctrl.h>
#include <shellapi.h>
#include <winhttp.h>
#include <windowsx.h>

#include <string>
#include <thread>
#include <vector>

#pragma comment(lib, "winhttp.lib")
#pragma comment(lib, "bcrypt.lib")

#include "UiTheme.h"
#include "CardShadow.h"
#include "fluxconfig/Hotkey.h"
#include "fluxmanager/Version.h"

namespace fluxphrase::app {

namespace {

constexpr wchar_t kSettingsDialogClass[] = L"FluxPhraseSettingsDialog";

constexpr int kIdMode = 3101;
constexpr int kIdLevel = 3102;
constexpr int kIdHotkey = 3103;
constexpr int kIdDir = 3104;
constexpr int kIdLanguage = 3105;
constexpr int kIdAutostart = 3106;

// 关于页手动检查更新（不自动检查）。后台线程只通过 PostMessage 回 UI 线程，
// 消息号避开 CardShadow(0x53) / ManagerWindow(0x54)。
constexpr UINT kMsgUpdateCheckDone = WM_APP + 0x70;
constexpr UINT kMsgUpdateDownloadDone = WM_APP + 0x71;
constexpr UINT kMsgUpdateProgress = WM_APP + 0x72;
constexpr wchar_t kUpdateManifestUrl[] = L"https://www.aiec.fun/fluxphrase/version.json";

enum class UpdateStatus {
  kIdle,
  kChecking,
  kUpToDate,
  kAvailable,
  kDownloading,
  kDownloaded,
  kFailed,
};

struct UpdateCheckOutcome {
  bool ok = false;
  std::wstring version;
  std::wstring url;
  std::wstring sha256;
  std::wstring error;
};

struct UpdateDownloadOutcome {
  bool ok = false;
  std::wstring path;
  std::wstring error;
};

struct SettingsDialogState {
  HWND hwnd = nullptr;
  HWND mode_label = nullptr;
  HWND mode = nullptr;
  HWND level_label = nullptr;
  HWND level = nullptr;
  HWND language_label = nullptr;
  HWND language = nullptr;
  HWND hotkey_label = nullptr;
  HWND hotkey = nullptr;
  HWND hotkey_hint = nullptr;
  HWND hotkey_warn = nullptr;
  HWND dir_label = nullptr;
  HWND dir = nullptr;
  HWND autostart_label = nullptr;
  HWND autostart = nullptr;  // owner-draw 开关（BS_OWNERDRAW，无勾选态样式）
  HWND ok = nullptr;
  HWND cancel = nullptr;
  HWND footer_line = nullptr;
  HFONT font = nullptr;
  HFONT title_font = nullptr;
  HFONT label_font = nullptr;
  HFONT button_font = nullptr;
  HFONT about_font = nullptr;
  HBRUSH bg_brush = nullptr;
  HBRUSH field_brush = nullptr;
  HBRUSH divider_brush = nullptr;
  int footer_top = 0;
  int dpi = 96;
  fluxshadow::Shadow shadow;  // M3c Task 4: card drop shadow
  int page = 0;  // 0 = 设置页，1 = 数据页，2 = 关于页
  bool autostart_enabled = true;  // 开关的即时状态（保存时才写回 result）
  RECT tab_settings{};  // 页眉标签「设置」命中区
  RECT tab_data{};      // 页眉标签「数据」命中区
  RECT tab_about{};     // 页眉标签「关于」命中区
  // 数据页四个动作按钮的命中区（整页自绘，见 PaintCard）。
  RECT data_export_library{};
  RECT data_import_library{};
  RECT data_export_migration{};
  RECT data_import_migration{};
  RECT link_rect{};     // 关于页 GitHub 链接命中区
  RECT update_rect{};   // 关于页「检查更新 / 更新」按钮命中区
  UpdateStatus update_status = UpdateStatus::kIdle;
  std::wstring update_version;
  std::wstring update_url;
  std::wstring update_sha256;
  std::wstring update_path;
  std::wstring update_error;
  int update_progress = -1;
  UINT update_gen = 0;  // 每次检查/下载递增，丢弃过期后台线程的回执
  bool done = false;
  int seed_mode_index = 0;
  int seed_level_index = 3;
  int seed_language_index = 0;
  std::wstring seed_hotkey;
  std::wstring seed_dir;
  HotkeyTestFn hotkey_test;
  DataActionFn data_action;  // 「数据」页四个动作的实现（由 main 接线）
  std::wstring hotkey_text;   // 当前（可能被用户改过）热键文本
  bool hotkey_active = true;  // 打开时全局热键是否真的注册成功
  bool hotkey_capturing = false;
  bool hotkey_dirty = false;  // 捕获已开始但还没拿到合法组合（字段停在占位符）
  SettingsDialogResult result;
};

int Scale(int value, int dpi) { return MulDiv(value, dpi, 96); }

// 显示器有效 DPI。工程 _WIN32_WINNT=0x0600 ⇒ SDK 不声明 shcore 的
// GetDpiForMonitor（Win8.1+），直接调用编译不过 ⇒ 动态取；取不到退回系统 DPI。
int MonitorDpi(HMONITOR mon) {
  if (mon != nullptr) {
    using GetDpiForMonitorFn = HRESULT(WINAPI*)(HMONITOR, int, UINT*, UINT*);
    static GetDpiForMonitorFn fn = []() -> GetDpiForMonitorFn {
      HMODULE shcore = LoadLibraryW(L"shcore.dll");
      if (shcore == nullptr) return static_cast<GetDpiForMonitorFn>(nullptr);
      return reinterpret_cast<GetDpiForMonitorFn>(GetProcAddress(shcore, "GetDpiForMonitor"));
    }();
    if (fn != nullptr) {
      UINT x = 0;
      UINT y = 0;
      if (SUCCEEDED(fn(mon, 0, &x, &y)) && x > 0) return static_cast<int>(x);
    }
  }
  HDC dc = GetDC(nullptr);
  const int dpi = GetDeviceCaps(dc, LOGPIXELSY);
  ReleaseDC(nullptr, dc);
  return dpi > 0 ? dpi : 96;
}

// 红字提醒（空串 ⇒ 隐藏）。
void ShowHotkeyWarning(SettingsDialogState* state, const std::wstring& text) {
  if (state->hotkey_warn == nullptr) return;
  SetWindowTextW(state->hotkey_warn, text.c_str());
  ShowWindow(state->hotkey_warn, text.empty() ? SW_HIDE : SW_SHOW);
}

void Layout(SettingsDialogState* state) {
  if (state->hwnd == nullptr) return;
  RECT rc{};
  if (!GetClientRect(state->hwnd, &rc)) return;
  const int width = rc.right;
  const int pad = Scale(16, state->dpi);
  const int label_h = Scale(14, state->dpi);
  const int field_h = Scale(32, state->dpi);
  const int button_w = Scale(80, state->dpi);
  const int button_h = Scale(32, state->dpi);
  const int button_gap = Scale(10, state->dpi);
  const int inner_w = width - 2 * pad;

  // 页眉标签条（设置 | 数据 | 关于）命中区，落在 46px 页眉带内。
  state->tab_settings = RECT{Scale(16, state->dpi), 0, Scale(76, state->dpi),
                             Scale(46, state->dpi)};
  state->tab_data = RECT{Scale(86, state->dpi), 0, Scale(146, state->dpi),
                         Scale(46, state->dpi)};
  state->tab_about = RECT{Scale(156, state->dpi), 0, Scale(216, state->dpi),
                          Scale(46, state->dpi)};
  // 数据页四个动作按钮的命中区（逻辑 px@96dpi：两列两行）。
  state->data_export_library = RECT{Scale(24, state->dpi), Scale(92, state->dpi),
                                    Scale(200, state->dpi), Scale(128, state->dpi)};
  state->data_import_library = RECT{Scale(220, state->dpi), Scale(92, state->dpi),
                                    Scale(396, state->dpi), Scale(128, state->dpi)};
  state->data_export_migration = RECT{Scale(24, state->dpi), Scale(140, state->dpi),
                                      Scale(200, state->dpi), Scale(176, state->dpi)};
  state->data_import_migration = RECT{Scale(220, state->dpi), Scale(140, state->dpi),
                                      Scale(396, state->dpi), Scale(176, state->dpi)};
  // 关于页 GitHub 链接命中区（逻辑 y164..188，与 PaintCard 对齐）。
  state->link_rect = RECT{pad, Scale(164, state->dpi), width - pad,
                          Scale(188, state->dpi)};
  // 关于页「检查更新 / 更新」按钮命中区（逻辑 x24..156, y268..300，与 PaintCard 对齐）。
  state->update_rect = RECT{Scale(24, state->dpi), Scale(268, state->dpi),
                            Scale(156, state->dpi), Scale(300, state->dpi)};

  // 卡片几何（逻辑 px@96dpi，客户 420×504，T25 开机启动行 +40）：页眉 46 /
  // 上屏方式标签 60 组合 78 / 日志级别标签 122 组合 140 / 界面语言标签 184 组合 202 /
  // 开机启动标签 246 开关 244 / 热键标签 286 框 304 / 提示 342 / 警示 360 /
  // 数据目录标签 386 框 404 / 脚线 448 / 按钮 460。
  if (state->mode_label != nullptr) {
    MoveWindow(state->mode_label, pad, Scale(60, state->dpi), inner_w, label_h, TRUE);
  }
  if (state->mode != nullptr) {
    SendMessageW(state->mode, CB_SETITEMHEIGHT, static_cast<WPARAM>(-1), Scale(30, state->dpi));
    MoveWindow(state->mode, pad, Scale(78, state->dpi), inner_w, Scale(200, state->dpi), TRUE);
  }
  if (state->level_label != nullptr) {
    MoveWindow(state->level_label, pad, Scale(122, state->dpi), inner_w, label_h, TRUE);
  }
  if (state->level != nullptr) {
    SendMessageW(state->level, CB_SETITEMHEIGHT, static_cast<WPARAM>(-1), Scale(30, state->dpi));
    MoveWindow(state->level, pad, Scale(140, state->dpi), inner_w, Scale(200, state->dpi), TRUE);
  }
  if (state->language_label != nullptr) {
    MoveWindow(state->language_label, pad, Scale(184, state->dpi), inner_w, label_h, TRUE);
  }
  if (state->language != nullptr) {
    SendMessageW(state->language, CB_SETITEMHEIGHT, static_cast<WPARAM>(-1), Scale(30, state->dpi));
    MoveWindow(state->language, pad, Scale(202, state->dpi), inner_w, Scale(200, state->dpi), TRUE);
  }
  if (state->autostart_label != nullptr) {
    MoveWindow(state->autostart_label, pad, Scale(246, state->dpi), inner_w, label_h, TRUE);
  }
  if (state->autostart != nullptr) {
    const int toggle = Scale(18, state->dpi);
    MoveWindow(state->autostart, width - pad - toggle, Scale(244, state->dpi), toggle, toggle, TRUE);
  }
  if (state->hotkey_label != nullptr) {
    MoveWindow(state->hotkey_label, pad, Scale(286, state->dpi), inner_w, label_h, TRUE);
  }
  if (state->hotkey != nullptr) {
    MoveWindow(state->hotkey, pad, Scale(304, state->dpi), inner_w, field_h, TRUE);
  }
  if (state->hotkey_hint != nullptr) {
    MoveWindow(state->hotkey_hint, pad, Scale(342, state->dpi), inner_w, label_h, TRUE);
  }
  if (state->hotkey_warn != nullptr) {
    MoveWindow(state->hotkey_warn, pad, Scale(360, state->dpi), inner_w, Scale(16, state->dpi), TRUE);
  }
  if (state->dir_label != nullptr) {
    MoveWindow(state->dir_label, pad, Scale(386, state->dpi), inner_w, label_h, TRUE);
  }
  if (state->dir != nullptr) {
    MoveWindow(state->dir, pad, Scale(404, state->dpi), inner_w, field_h, TRUE);
  }
  state->footer_top = Scale(448, state->dpi);
  if (state->footer_line != nullptr) {
    MoveWindow(state->footer_line, 0, state->footer_top, width, 1, TRUE);
  }

  const int button_y = state->footer_top + Scale(12, state->dpi);
  const int cancel_x = width - pad - button_w;
  const int ok_x = cancel_x - button_gap - button_w;
  if (state->ok != nullptr) {
    MoveWindow(state->ok, ok_x, button_y, button_w, button_h, TRUE);
  }
  if (state->cancel != nullptr) {
    MoveWindow(state->cancel, cancel_x, button_y, button_w, button_h, TRUE);
  }
}

// 存在未提交的热键修改：正在捕获 / 停在占位符 / 已捕获新组合但还没点「保存」。
bool HotkeyEditPending(const SettingsDialogState* state) {
  return state->hotkey_capturing || state->hotkey_dirty ||
         state->hotkey_text != state->seed_hotkey;
}

// Esc：放弃本次热键修改、退出捕获态并把字段恢复成打开卡片时的原值（seed）；
// 卡片本身不关，用户改的其它项仍可保存（再按一次 Esc 才取消整卡）。
// 必须恢复到 seed_hotkey 而不是 hotkey_text：捕获成功那一刻 hotkey_text 已被
// 覆写成新组合（见 HotkeySubclassProc），冲突未保存时按 Esc 也要回到原值。
void AbandonHotkeyEdit(SettingsDialogState* state) {
  if (state == nullptr) return;
  state->hotkey_capturing = false;
  state->hotkey_dirty = false;
  state->hotkey_text = state->seed_hotkey;
  if (state->hotkey != nullptr) {
    SetWindowTextW(state->hotkey, state->seed_hotkey.c_str());
  }
  ShowHotkeyWarning(state, L"");
}

// 热键捕获：点击输入框 → 直接按下 Ctrl/Alt/Shift/Win + 键。
// 捕获期间吞掉字符回显；捕获到合法组合后立刻探测冲突并红字提醒。
LRESULT CALLBACK HotkeySubclassProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id,
                                    DWORD_PTR ref) {
  (void)id;  // 子类 id 未使用：保留参数只为匹配子类过程签名
  auto* state = reinterpret_cast<SettingsDialogState*>(ref);
  if (state == nullptr) {
    return DefSubclassProc(hwnd, msg, wp, lp);
  }
  switch (msg) {
    case WM_LBUTTONDOWN: {
      state->hotkey_capturing = true;
      state->hotkey_dirty = true;
      SetFocus(hwnd);
      SetWindowTextW(hwnd, Tr(L"按下组合键…"));
      ShowHotkeyWarning(state, L"");
      return 0;  // 吃掉点击：不弹文本插入符
    }
    case WM_KEYDOWN:
    case WM_SYSKEYDOWN: {
      if (!state->hotkey_capturing) break;
      const UINT vk = static_cast<UINT>(wp);
      if (vk == VK_ESCAPE) {
        // 捕获控件自己收到 Esc（例如焦点不在对话框默认处理路径上）时同样放弃修改。
        AbandonHotkeyEdit(state);
        return 0;
      }
      if (vk == VK_SHIFT || vk == VK_CONTROL || vk == VK_MENU || vk == VK_LWIN ||
          vk == VK_RWIN) {
        return 0;  // 纯修饰键不提交
      }
      unsigned int mods = 0;
      if (GetKeyState(VK_CONTROL) & 0x8000) mods |= fluxphrase::config::kModCtrl;
      if (GetKeyState(VK_MENU) & 0x8000) mods |= fluxphrase::config::kModAlt;
      if (GetKeyState(VK_SHIFT) & 0x8000) mods |= fluxphrase::config::kModShift;
      if ((GetKeyState(VK_LWIN) & 0x8000) || (GetKeyState(VK_RWIN) & 0x8000)) {
        mods |= fluxphrase::config::kModWin;
      }
      if (mods == 0) {
        ShowHotkeyWarning(state, Tr(L"全局热键需要 Ctrl / Alt / Shift / Win 至少一个修饰键"));
        return 0;
      }
      fluxphrase::config::HotkeySpec spec{};
      spec.modifiers = mods;
      spec.vk = vk;
      const std::wstring text = fluxphrase::config::FormatHotkey(spec);
      if (text.empty()) {
        ShowHotkeyWarning(state, Tr(L"该按键暂不支持，请换一个组合键"));
        return 0;
      }
      state->hotkey_capturing = false;
      state->hotkey_dirty = false;
      SetWindowTextW(hwnd, text.c_str());
      state->hotkey_text = text;
      if (state->hotkey_test) {
        std::wstring err;
        if (!state->hotkey_test(text, &err)) {
          ShowHotkeyWarning(state, err.empty() ? Tr(L"该组合键不可用，请换一个") : err);
        } else {
          ShowHotkeyWarning(state, L"");
        }
      }
      return 0;
    }
    case WM_CHAR: {
      if (state->hotkey_capturing) return 0;  // 捕获期间不回显字符
      break;
    }
    default:
      break;
  }
  return DefSubclassProc(hwnd, msg, wp, lp);
}

// 切换设置/关于页：设置页子控件整体显隐，关于页全自绘（PaintCard）。
void SetPage(SettingsDialogState* state, int page) {
  if (state->page == page) return;
  // 离开设置页时放弃未完成的热键捕获（子类 proc 没有 WM_KILLFOCUS 兜底）。
  if (state->page == 0 && page != 0) AbandonHotkeyEdit(state);
  state->page = page;
  const bool settings = (page == 0);
  const int show = settings ? SW_SHOW : SW_HIDE;
  HWND children[] = {state->mode_label, state->mode, state->level_label, state->level,
                     state->language_label, state->language, state->hotkey_label,
                     state->hotkey, state->hotkey_hint, state->dir_label, state->dir,
                     state->autostart_label, state->autostart};
  for (HWND h : children) {
    if (h != nullptr) ShowWindow(h, show);
  }
  // 热键警示只在设置页且确有文案时可见。
  if (state->hotkey_warn != nullptr) {
    const bool warn = settings && GetWindowTextLengthW(state->hotkey_warn) > 0;
    ShowWindow(state->hotkey_warn, warn ? SW_SHOW : SW_HIDE);
  }
  if (state->hwnd != nullptr) InvalidateRect(state->hwnd, nullptr, TRUE);
  // 焦点移到当前页的可交互控件，避免焦点留在隐藏控件上。
  if (settings) {
    if (state->mode != nullptr) SetFocus(state->mode);
  } else {
    if (state->ok != nullptr) SetFocus(state->ok);
  }
}

// 开机启动开关：18×18 圆角小方框，开=强调色底+白勾，关=白底+浅边框。
void DrawAutostartToggle(SettingsDialogState* state, const DRAWITEMSTRUCT* dis) {
  if (dis == nullptr) return;
  const RECT rc = dis->rcItem;
  const int radius = Scale(4, state->dpi);
  if (state->autostart_enabled) {
    fluxui::FillRoundRect(dis->hDC, rc, radius, fluxui::kAccent);
    const int x1 = rc.left + Scale(4, state->dpi);
    const int y1 = rc.top + Scale(9, state->dpi);
    const int x2 = rc.left + Scale(7, state->dpi);
    const int y2 = rc.bottom - Scale(5, state->dpi);
    const int x3 = rc.right - Scale(4, state->dpi);
    const int y3 = rc.top + Scale(5, state->dpi);
    for (int d = 0; d < 2; ++d) {
      fluxui::DrawLine(dis->hDC, x1, y1 + d, x2, y2 + d, RGB(255, 255, 255));
      fluxui::DrawLine(dis->hDC, x2, y2 + d, x3, y3 + d, RGB(255, 255, 255));
    }
  } else {
    fluxui::DrawSelectFrame(dis->hDC, rc, radius, RGB(255, 255, 255), fluxui::kFieldBorder);
  }
}

void TryAccept(SettingsDialogState* state) {
  const LRESULT mode_sel = SendMessageW(state->mode, CB_GETCURSEL, 0, 0);
  const LRESULT level_sel = SendMessageW(state->level, CB_GETCURSEL, 0, 0);
  state->result.inject_mode = (mode_sel == 1) ? L"sendinput" : L"clipboard";
  int level_index = (level_sel == CB_ERR) ? 3 : static_cast<int>(level_sel);
  if (level_index < 0) level_index = 0;
  if (level_index > 3) level_index = 3;
  state->result.log_level = static_cast<fluxphrase::config::LogLevel>(level_index);

  // 语言：0 auto（跟随系统）/ 1 zh-CN / 2 en-US。
  const LRESULT lang_sel = SendMessageW(state->language, CB_GETCURSEL, 0, 0);
  if (lang_sel == 1) {
    state->result.language = L"zh-CN";
  } else if (lang_sel == 2) {
    state->result.language = L"en-US";
  } else {
    state->result.language = L"auto";
  }

  // 热键校验：改了才重测（没改就沿用当前已注册的那一个）。
  // 捕获已开始但还没落到合法组合（字段停在「按下组合键…」占位符）⇒ 判为非法，
  // 必须红字拦住且不关卡片；否则「没改」会被误当成「沿用旧值」而静默接受。
  if (state->hotkey_capturing || state->hotkey_dirty) {
    ShowHotkeyWarning(state, Tr(L"热键还没设置好：请按下组合键，或按 Esc 放弃本次修改"));
    SetFocus(state->hotkey);
    return;
  }
  const std::wstring hotkey = state->hotkey_text;
  if (hotkey != state->seed_hotkey) {
    fluxphrase::config::HotkeySpec spec{};
    if (!fluxphrase::config::ParseHotkey(hotkey, &spec)) {
      ShowHotkeyWarning(state, Tr(L"热键无效：请用 Ctrl/Alt/Shift/Win + 按键 的组合"));
      SetFocus(state->hotkey);
      return;
    }
    if (state->hotkey_test) {
      std::wstring err;
      if (!state->hotkey_test(hotkey, &err)) {
        ShowHotkeyWarning(state, err.empty() ? Tr(L"该组合键不可用，请换一个") : err);
        SetFocus(state->hotkey);
        return;
      }
    }
  }
  state->result.autostart = state->autostart_enabled;
  state->result.hotkey = hotkey;
  state->result.accepted = true;
  state->done = true;
}

void CreateChildren(SettingsDialogState* state) {
  if (state->hwnd == nullptr) return;
  const HINSTANCE instance =
      reinterpret_cast<HINSTANCE>(GetWindowLongPtrW(state->hwnd, GWLP_HINSTANCE));
  const auto id = [](int value) {
    return reinterpret_cast<HMENU>(static_cast<INT_PTR>(value));
  };
  const DWORD base = WS_CHILD | WS_VISIBLE;
  const DWORD combo_style = base | WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST | CBS_HASSTRINGS | CBS_OWNERDRAWFIXED;
  const DWORD readonly_style = base | ES_READONLY | ES_AUTOHSCROLL;

  // 组合框最先建（高矩形含下拉列表）；其余兄弟后建，天然在其上。
  state->mode = CreateWindowExW(0, WC_COMBOBOXW, L"", combo_style, 0, 0, 0, 0, state->hwnd,
                                id(kIdMode), instance, nullptr);
  state->level = CreateWindowExW(0, WC_COMBOBOXW, L"", combo_style, 0, 0, 0, 0, state->hwnd,
                                 id(kIdLevel), instance, nullptr);
  state->language = CreateWindowExW(0, WC_COMBOBOXW, L"", combo_style, 0, 0, 0, 0, state->hwnd,
                                    id(kIdLanguage), instance, nullptr);
  state->mode_label = CreateWindowExW(0, L"STATIC", Tr(L"上屏方式"), base | SS_LEFT | SS_NOPREFIX,
                                      0, 0, 0, 0, state->hwnd, nullptr, instance, nullptr);
  state->level_label = CreateWindowExW(0, L"STATIC", Tr(L"日志级别"), base | SS_LEFT | SS_NOPREFIX,
                                       0, 0, 0, 0, state->hwnd, nullptr, instance, nullptr);
  state->language_label =
      CreateWindowExW(0, L"STATIC", Tr(L"界面语言"), base | SS_LEFT | SS_NOPREFIX, 0, 0, 0, 0,
                      state->hwnd, nullptr, instance, nullptr);
  state->hotkey_label = CreateWindowExW(0, L"STATIC", Tr(L"唤出热键"), base | SS_LEFT | SS_NOPREFIX,
                                        0, 0, 0, 0, state->hwnd, nullptr, instance, nullptr);
  // 热键框：可聚焦 + 只读显示（真捕获靠子类化按键，不让用户直接打字）。
  state->hotkey = CreateWindowExW(0, L"EDIT", L"", base | WS_TABSTOP | ES_READONLY,
                                   0, 0, 0, 0, state->hwnd, id(kIdHotkey), instance, nullptr);
  state->hotkey_hint =
      CreateWindowExW(0, L"STATIC", Tr(L"点击输入框，按下组合键（Ctrl/Alt/Shift/Win + 键）"),
                      base | SS_LEFT | SS_NOPREFIX, 0, 0, 0, 0, state->hwnd, nullptr, instance,
                      nullptr);
  state->hotkey_warn = CreateWindowExW(0, L"STATIC", L"", base | SS_LEFT | SS_NOPREFIX,
                                       0, 0, 0, 0, state->hwnd, nullptr, instance, nullptr);
  state->dir_label = CreateWindowExW(0, L"STATIC", Tr(L"数据目录"), base | SS_LEFT | SS_NOPREFIX,
                                     0, 0, 0, 0, state->hwnd, nullptr, instance, nullptr);
  state->dir = CreateWindowExW(0, L"EDIT", L"", readonly_style, 0, 0, 0, 0, state->hwnd,
                               id(kIdDir), instance, nullptr);
  state->autostart_label = CreateWindowExW(0, L"STATIC", Tr(L"开机启动"),
                                           base | SS_LEFT | SS_NOPREFIX, 0, 0, 0, 0,
                                           state->hwnd, nullptr, instance, nullptr);
  state->autostart = CreateWindowExW(0, L"BUTTON", L"", base | WS_TABSTOP | BS_OWNERDRAW,
                                     0, 0, 0, 0, state->hwnd, id(kIdAutostart), instance,
                                     nullptr);
  state->footer_line = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | SS_LEFT | SS_NOPREFIX,
                                       0, 0, 0, 0, state->hwnd, nullptr, instance, nullptr);
  state->ok = CreateWindowExW(0, L"BUTTON", Tr(L"保存"),
                              base | WS_TABSTOP | BS_OWNERDRAW | BS_DEFPUSHBUTTON, 0, 0, 0, 0,
                              state->hwnd, id(IDOK), instance, nullptr);
  state->cancel = CreateWindowExW(0, L"BUTTON", Tr(L"取消"), base | WS_TABSTOP | BS_OWNERDRAW, 0, 0,
                                  0, 0, state->hwnd, id(IDCANCEL), instance, nullptr);
  // 三 combo z 序：依次压 language、level（后建）、mode（最先建）⇒ mode 最底、
  // level 在其上、language 再上，三者均在其余兄弟之下，避免高矩形擦除覆盖兄弟控件。
  if (state->language != nullptr) {
    SetWindowPos(state->language, HWND_BOTTOM, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
  }
  if (state->level != nullptr) {
    SetWindowPos(state->level, HWND_BOTTOM, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
  }
  if (state->mode != nullptr) {
    SetWindowPos(state->mode, HWND_BOTTOM, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
  }

  SendMessageW(state->mode, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(Tr(L"剪贴板粘贴")));
  SendMessageW(state->mode, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(Tr(L"逐字输入")));
  SendMessageW(state->mode, CB_SETCURSEL, static_cast<WPARAM>(state->seed_mode_index), 0);
  SendMessageW(state->level, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"debug"));
  SendMessageW(state->level, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"info"));
  SendMessageW(state->level, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"warn"));
  SendMessageW(state->level, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"error"));
  SendMessageW(state->level, CB_SETCURSEL, static_cast<WPARAM>(state->seed_level_index), 0);
  SendMessageW(state->language, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(Tr(L"跟随系统")));
  SendMessageW(state->language, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(Tr(L"简体中文")));
  SendMessageW(state->language, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(Tr(L"英文")));
  SendMessageW(state->language, CB_SETCURSEL, static_cast<WPARAM>(state->seed_language_index), 0);
  SetWindowTextW(state->hotkey, state->seed_hotkey.c_str());
  SetWindowTextW(state->dir, state->seed_dir.c_str());
  // 热键捕获子类化（refdata 传 state）。
  if (state->hotkey != nullptr) {
    SetWindowSubclass(state->hotkey, HotkeySubclassProc, 3103,
                      reinterpret_cast<DWORD_PTR>(state));
  }
  // 警示条默认隐藏（无冲突不占位）。
  if (state->hotkey_warn != nullptr) {
    ShowWindow(state->hotkey_warn, SW_HIDE);
  }
}

void ApplyFont(SettingsDialogState* state) {
  const HWND body[] = {state->mode, state->level, state->language, state->hotkey, state->dir};
  for (HWND child : body) {
    if (child != nullptr && state->font != nullptr) {
      SendMessageW(child, WM_SETFONT, reinterpret_cast<WPARAM>(state->font), TRUE);
    }
  }
  const HWND labels[] = {state->mode_label, state->level_label, state->language_label,
                         state->hotkey_label, state->hotkey_hint, state->dir_label,
                         state->autostart_label};
  for (HWND child : labels) {
    if (child != nullptr && state->label_font != nullptr) {
      SendMessageW(child, WM_SETFONT, reinterpret_cast<WPARAM>(state->label_font), TRUE);
    }
  }
}

// ---- 手动检查更新：WinHTTP 拉清单 / 下载 / SHA-256 校验 ----

std::wstring Utf8ToWide(const std::string& bytes) {
  if (bytes.empty()) return L"";
  const int len = MultiByteToWideChar(CP_UTF8, 0, bytes.data(),
                                      static_cast<int>(bytes.size()), nullptr, 0);
  if (len <= 0) return L"";
  std::wstring out(static_cast<size_t>(len), L'\0');
  MultiByteToWideChar(CP_UTF8, 0, bytes.data(), static_cast<int>(bytes.size()),
                      &out[0], len);
  return out;
}

// 极简 JSON 字符串取值：在 from 之后找 "key" : "value"（支持常见转义），
// 足够解析 version.json 的 version / sha256 / platforms.*.url。
bool ExtractJsonString(const std::wstring& text, const wchar_t* key, size_t from,
                       std::wstring* out, size_t* after = nullptr) {
  const std::wstring needle = std::wstring(L"\"") + key + L"\"";
  size_t pos = text.find(needle, from);
  if (pos == std::wstring::npos) return false;
  pos += needle.size();
  const auto skip_ws = [&text, &pos]() {
    while (pos < text.size() && (text[pos] == L' ' || text[pos] == L'\t' ||
                                 text[pos] == L'\r' || text[pos] == L'\n')) {
      ++pos;
    }
  };
  skip_ws();
  if (pos >= text.size() || text[pos] != L':') return false;
  ++pos;
  skip_ws();
  if (pos >= text.size() || text[pos] != L'"') return false;
  ++pos;
  std::wstring value;
  while (pos < text.size()) {
    const wchar_t c = text[pos++];
    if (c == L'\\' && pos < text.size()) {
      const wchar_t esc = text[pos++];
      if (esc == L'"' || esc == L'\\' || esc == L'/') {
        value.push_back(esc);
      } else if (esc == L'n') {
        value.push_back(L'\n');
      } else if (esc == L'r') {
        value.push_back(L'\r');
      } else if (esc == L't') {
        value.push_back(L'\t');
      } else {
        value.push_back(L'\\');
        value.push_back(esc);
      }
    } else if (c == L'"') {
      *out = value;
      if (after != nullptr) *after = pos;
      return true;
    } else {
      value.push_back(c);
    }
  }
  return false;
}

// 版本比较：按点分数字段逐段比（1.3.0 > 1.2.4）；缺的段按 0 处理。
int CompareVersions(const std::wstring& a, const std::wstring& b) {
  size_t ia = 0;
  size_t ib = 0;
  while (ia < a.size() || ib < b.size()) {
    long va = 0;
    long vb = 0;
    while (ia < a.size() && a[ia] >= L'0' && a[ia] <= L'9') {
      va = va * 10 + (a[ia] - L'0');
      ++ia;
    }
    while (ib < b.size() && b[ib] >= L'0' && b[ib] <= L'9') {
      vb = vb * 10 + (b[ib] - L'0');
      ++ib;
    }
    if (va != vb) return va < vb ? -1 : 1;
    while (ia < a.size() && a[ia] != L'.') ++ia;
    while (ib < b.size() && b[ib] != L'.') ++ib;
    if (ia < a.size()) ++ia;
    if (ib < b.size()) ++ib;
  }
  return 0;
}

bool EqualsIgnoreCase(const std::wstring& a, const std::wstring& b) {
  if (a.size() != b.size()) return false;
  for (size_t i = 0; i < a.size(); ++i) {
    if (towlower(a[i]) != towlower(b[i])) return false;
  }
  return true;
}

struct HttpHandlePair {
  HINTERNET session = nullptr;
  HINTERNET connect = nullptr;
  HINTERNET request = nullptr;
};

void CloseHttp(HttpHandlePair* h) {
  if (h->request != nullptr) WinHttpCloseHandle(h->request);
  if (h->connect != nullptr) WinHttpCloseHandle(h->connect);
  if (h->session != nullptr) WinHttpCloseHandle(h->session);
  h->request = nullptr;
  h->connect = nullptr;
  h->session = nullptr;
}

// 发起一个 HTTPS/HTTP GET 并等待响应头；失败时 *last_error 写入系统错误码。
bool OpenHttpGet(const std::wstring& url, HttpHandlePair* h, DWORD* last_error) {
  h->session = nullptr;
  h->connect = nullptr;
  h->request = nullptr;
  URL_COMPONENTS uc{};
  uc.dwStructSize = sizeof(uc);
  wchar_t host[256] = {};
  wchar_t path[2048] = {};
  wchar_t extra[1024] = {};
  uc.lpszHostName = host;
  uc.dwHostNameLength = ARRAYSIZE(host) - 1;
  uc.lpszUrlPath = path;
  uc.dwUrlPathLength = ARRAYSIZE(path) - 1;
  uc.lpszExtraInfo = extra;
  uc.dwExtraInfoLength = ARRAYSIZE(extra) - 1;
  if (!WinHttpCrackUrl(url.c_str(), 0, 0, &uc)) {
    *last_error = GetLastError();
    return false;
  }
  host[uc.dwHostNameLength] = L'\0';
  path[uc.dwUrlPathLength] = L'\0';
  extra[uc.dwExtraInfoLength] = L'\0';
  const std::wstring target = std::wstring(path) + extra;
  const std::wstring agent = std::wstring(L"FluxPhrase/") + fluxmanager::kVersion;
  h->session = WinHttpOpen(agent.c_str(), WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                           WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
  if (h->session == nullptr) {
    *last_error = GetLastError();
    return false;
  }
  WinHttpSetTimeouts(h->session, 10000, 10000, 15000, 30000);
  h->connect = WinHttpConnect(h->session, host, uc.nPort, 0);
  if (h->connect == nullptr) {
    *last_error = GetLastError();
    CloseHttp(h);
    return false;
  }
  const DWORD flags = (uc.nScheme == INTERNET_SCHEME_HTTPS) ? WINHTTP_FLAG_SECURE : 0;
  h->request = WinHttpOpenRequest(h->connect, L"GET", target.c_str(), nullptr,
                                  WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
  if (h->request == nullptr) {
    *last_error = GetLastError();
    CloseHttp(h);
    return false;
  }
  if (!WinHttpSendRequest(h->request, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
                          WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
      !WinHttpReceiveResponse(h->request, nullptr)) {
    *last_error = GetLastError();
    CloseHttp(h);
    return false;
  }
  return true;
}

bool QueryHttpStatus(HINTERNET request, int* status) {
  DWORD code = 0;
  DWORD size = sizeof(code);
  if (!WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                           WINHTTP_HEADER_NAME_BY_INDEX, &code, &size,
                           WINHTTP_NO_HEADER_INDEX)) {
    return false;
  }
  *status = static_cast<int>(code);
  return true;
}

struct HttpTextResponse {
  bool ok = false;  // 网络层成功且 HTTP 200
  int status = 0;
  DWORD error = 0;
  std::string body;
};

HttpTextResponse HttpGetText(const std::wstring& url) {
  HttpTextResponse res;
  HttpHandlePair h;
  if (!OpenHttpGet(url, &h, &res.error)) return res;
  if (!QueryHttpStatus(h.request, &res.status)) {
    res.error = GetLastError();
    CloseHttp(&h);
    return res;
  }
  if (res.status != 200) {
    CloseHttp(&h);
    return res;
  }
  for (;;) {
    DWORD avail = 0;
    if (!WinHttpQueryDataAvailable(h.request, &avail)) {
      res.error = GetLastError();
      res.status = 0;
      break;
    }
    if (avail == 0) {
      res.ok = true;
      break;
    }
    const DWORD want = avail > 65536 ? 65536 : avail;
    std::string chunk(static_cast<size_t>(want), '\0');
    DWORD read = 0;
    if (!WinHttpReadData(h.request, &chunk[0], want, &read)) {
      res.error = GetLastError();
      res.status = 0;
      break;
    }
    if (read == 0) {
      res.ok = true;
      break;
    }
    chunk.resize(read);
    res.body += chunk;
    if (res.body.size() > 512 * 1024) {
      res.error = ERROR_FILE_TOO_LARGE;
      res.status = 0;
      break;
    }
  }
  CloseHttp(&h);
  return res;
}

// 流式下载到 path，按 Content-Length 通过进度消息回 UI 线程。
bool DownloadToFile(const std::wstring& url, const std::wstring& path, HWND hwnd, UINT gen,
                    std::wstring* error) {
  HttpHandlePair h;
  DWORD err = 0;
  if (!OpenHttpGet(url, &h, &err)) {
    *error = std::wstring(Tr(L"下载更新失败（错误码 ")) + std::to_wstring(err) + Tr(L"）");
    return false;
  }
  int status = 0;
  if (!QueryHttpStatus(h.request, &status)) {
    err = GetLastError();
    CloseHttp(&h);
    *error = std::wstring(Tr(L"下载更新失败（错误码 ")) + std::to_wstring(err) + Tr(L"）");
    return false;
  }
  if (status != 200) {
    CloseHttp(&h);
    *error = std::wstring(Tr(L"更新服务器返回 HTTP ")) + std::to_wstring(status);
    return false;
  }
  DWORD total = 0;
  DWORD total_size = sizeof(total);
  WinHttpQueryHeaders(h.request, WINHTTP_QUERY_CONTENT_LENGTH | WINHTTP_QUERY_FLAG_NUMBER,
                      WINHTTP_HEADER_NAME_BY_INDEX, &total, &total_size,
                      WINHTTP_NO_HEADER_INDEX);
  HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                            FILE_ATTRIBUTE_NORMAL, nullptr);
  if (file == INVALID_HANDLE_VALUE) {
    err = GetLastError();
    CloseHttp(&h);
    *error = std::wstring(Tr(L"无法保存更新文件（错误码 ")) + std::to_wstring(err) + Tr(L"）");
    return false;
  }
  PostMessageW(hwnd, kMsgUpdateProgress, static_cast<WPARAM>(gen), static_cast<LPARAM>(-1));
  ULONGLONG received = 0;
  int last_percent = -1;
  bool ok = true;
  for (;;) {
    DWORD avail = 0;
    if (!WinHttpQueryDataAvailable(h.request, &avail)) {
      err = GetLastError();
      ok = false;
      break;
    }
    if (avail == 0) break;
    const DWORD want = avail > 65536 ? 65536 : avail;
    std::vector<char> buf(static_cast<size_t>(want));
    DWORD read = 0;
    if (!WinHttpReadData(h.request, buf.data(), want, &read)) {
      err = GetLastError();
      ok = false;
      break;
    }
    if (read == 0) break;
    DWORD written = 0;
    if (!WriteFile(file, buf.data(), read, &written, nullptr) || written != read) {
      err = GetLastError();
      if (err == 0) err = ERROR_WRITE_FAULT;
      ok = false;
      break;
    }
    received += read;
    if (total > 0) {
      int percent = static_cast<int>((received * 100) / total);
      if (percent > 99) percent = 99;
      if (percent != last_percent) {
        last_percent = percent;
        PostMessageW(hwnd, kMsgUpdateProgress, static_cast<WPARAM>(gen),
                     static_cast<LPARAM>(percent));
      }
    }
  }
  CloseHandle(file);
  CloseHttp(&h);
  if (!ok) {
    DeleteFileW(path.c_str());
    *error = std::wstring(Tr(L"下载更新失败（错误码 ")) + std::to_wstring(err) + Tr(L"）");
    return false;
  }
  return true;
}

// 文件 SHA-256（小写十六进制）。
bool Sha256FileHex(const std::wstring& path, std::wstring* hex) {
  BCRYPT_ALG_HANDLE alg = nullptr;
  if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) != 0) return false;
  DWORD obj_len = 0;
  DWORD hash_len = 0;
  DWORD cb = 0;
  std::vector<UCHAR> obj;
  BCRYPT_HASH_HANDLE hash = nullptr;
  HANDLE file = INVALID_HANDLE_VALUE;
  bool ok = false;
  do {
    if (BCryptGetProperty(alg, BCRYPT_OBJECT_LENGTH, reinterpret_cast<PUCHAR>(&obj_len),
                          sizeof(obj_len), &cb, 0) != 0) {
      break;
    }
    if (BCryptGetProperty(alg, BCRYPT_HASH_LENGTH, reinterpret_cast<PUCHAR>(&hash_len),
                          sizeof(hash_len), &cb, 0) != 0) {
      break;
    }
    if (obj_len == 0 || hash_len == 0) break;
    obj.resize(obj_len);
    if (BCryptCreateHash(alg, &hash, obj.data(), obj_len, nullptr, 0, 0) != 0) break;
    file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                       FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (file == INVALID_HANDLE_VALUE) break;
    std::vector<UCHAR> buf(65536);
    bool read_ok = true;
    for (;;) {
      DWORD read = 0;
      if (!ReadFile(file, buf.data(), static_cast<DWORD>(buf.size()), &read, nullptr)) {
        if (GetLastError() == ERROR_HANDLE_EOF) break;
        read_ok = false;
        break;
      }
      if (read == 0) break;
      if (BCryptHashData(hash, buf.data(), read, 0) != 0) {
        read_ok = false;
        break;
      }
    }
    if (!read_ok) break;
    std::vector<UCHAR> digest(hash_len);
    if (BCryptFinishHash(hash, digest.data(), hash_len, 0) != 0) break;
    static const wchar_t kHex[] = L"0123456789abcdef";
    hex->clear();
    hex->reserve(static_cast<size_t>(hash_len) * 2);
    for (UCHAR byte : digest) {
      hex->push_back(kHex[byte >> 4]);
      hex->push_back(kHex[byte & 0x0F]);
    }
    ok = true;
  } while (false);
  if (file != INVALID_HANDLE_VALUE) CloseHandle(file);
  if (hash != nullptr) BCryptDestroyHash(hash);
  BCryptCloseAlgorithmProvider(alg, 0);
  return ok;
}

bool UpdateCanRetryDownload(const SettingsDialogState* state) {
  return !state->update_version.empty() && !state->update_url.empty() &&
         !state->update_sha256.empty();
}

const wchar_t* UpdateButtonLabel(const SettingsDialogState* state) {
  switch (state->update_status) {
    case UpdateStatus::kAvailable:
    case UpdateStatus::kDownloading:
    case UpdateStatus::kDownloaded:
      return Tr(L"更新");
    case UpdateStatus::kFailed:
      return UpdateCanRetryDownload(state) ? Tr(L"重试") : Tr(L"检查更新");
    default:
      return Tr(L"检查更新");
  }
}

bool UpdateButtonEnabled(const SettingsDialogState* state) {
  return state->update_status != UpdateStatus::kChecking &&
         state->update_status != UpdateStatus::kDownloading &&
         state->update_status != UpdateStatus::kDownloaded;
}

std::wstring UpdateStatusText(const SettingsDialogState* state) {
  switch (state->update_status) {
    case UpdateStatus::kIdle:
      return L"";
    case UpdateStatus::kChecking:
      return Tr(L"正在检查更新…");
    case UpdateStatus::kUpToDate:
      return std::wstring(Tr(L"已是最新版本")) + L" (v" + fluxmanager::kVersion + L")";
    case UpdateStatus::kAvailable:
      return std::wstring(Tr(L"发现新版本")) + L" v" + state->update_version;
    case UpdateStatus::kDownloading: {
      std::wstring text = Tr(L"正在下载更新…");
      if (state->update_progress >= 0) {
        text += L" " + std::to_wstring(state->update_progress) + L"%";
      }
      return text;
    }
    case UpdateStatus::kDownloaded:
      return Tr(L"下载完成，正在启动安装程序…");
    case UpdateStatus::kFailed:
      return std::wstring(Tr(L"更新失败：")) + state->update_error;
  }
  return L"";
}

void DrawUpdateButton(SettingsDialogState* state, HDC dc) {
  RECT rc = state->update_rect;
  const int radius = Scale(8, state->dpi);
  const bool enabled = UpdateButtonEnabled(state);
  if (enabled) {
    fluxui::FillRoundRect(dc, rc, radius, fluxui::kAccent);
  } else {
    fluxui::DrawSelectFrame(dc, rc, radius, fluxui::kSelection, fluxui::kCancelBorder);
  }
  HGDIOBJ old_font = SelectObject(dc, state->button_font);
  SetBkMode(dc, TRANSPARENT);
  SetTextColor(dc, enabled ? RGB(255, 255, 255) : fluxui::kTextSecondary);
  DrawTextW(dc, UpdateButtonLabel(state), -1, &rc,
            DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
  SelectObject(dc, old_font);
}

// 发起后台检查更新（只手动触发，不自动检查）。
void StartUpdateCheck(SettingsDialogState* state) {
  if (state->hwnd == nullptr) return;
  if (!UpdateButtonEnabled(state)) return;
  state->update_status = UpdateStatus::kChecking;
  state->update_error.clear();
  state->update_progress = -1;
  ++state->update_gen;
  if (state->update_gen == 0) state->update_gen = 1;
  const UINT gen = state->update_gen;
  const HWND hwnd = state->hwnd;
  InvalidateRect(hwnd, nullptr, TRUE);
  std::thread([hwnd, gen]() {
    auto* out = new UpdateCheckOutcome();
    const std::wstring url = std::wstring(kUpdateManifestUrl) + L"?ts=" +
                             std::to_wstring(GetTickCount64());
    const HttpTextResponse res = HttpGetText(url);
    if (!res.ok) {
      if (res.status != 0) {
        out->error = std::wstring(Tr(L"更新服务器返回 HTTP ")) + std::to_wstring(res.status);
      } else {
        out->error = std::wstring(Tr(L"无法连接更新服务器（错误码 ")) +
                     std::to_wstring(res.error) + Tr(L"）");
      }
    } else {
      const std::wstring text = Utf8ToWide(res.body);
      std::wstring version;
      std::wstring sha;
      std::wstring dl_url;
      const size_t platforms = text.find(L"\"platforms\"");
      const bool parsed = ExtractJsonString(text, L"version", 0, &version) &&
                          ExtractJsonString(text, L"sha256", 0, &sha) &&
                          platforms != std::wstring::npos &&
                          ExtractJsonString(text, L"url", platforms, &dl_url);
      if (!version.empty() && (version[0] == L'v' || version[0] == L'V')) version.erase(0, 1);
      if (!parsed || version.empty() || sha.empty() || dl_url.empty()) {
        out->error = Tr(L"更新清单解析失败");
      } else {
        out->ok = true;
        out->version = version;
        out->url = dl_url;
        out->sha256 = sha;
      }
    }
    if (!PostMessageW(hwnd, kMsgUpdateCheckDone, static_cast<WPARAM>(gen),
                      reinterpret_cast<LPARAM>(out))) {
      delete out;
    }
  }).detach();
}

// 发起后台下载 + SHA-256 校验；成功回执由 UI 线程启动安装程序。
void StartUpdateDownload(SettingsDialogState* state) {
  if (state->hwnd == nullptr || !UpdateCanRetryDownload(state)) return;
  if (state->update_status == UpdateStatus::kDownloading ||
      state->update_status == UpdateStatus::kDownloaded) {
    return;
  }
  wchar_t temp[MAX_PATH] = {};
  if (GetTempPathW(MAX_PATH, temp) == 0) {
    state->update_status = UpdateStatus::kFailed;
    state->update_error = std::wstring(Tr(L"无法保存更新文件（错误码 ")) +
                          std::to_wstring(GetLastError()) + Tr(L"）");
    InvalidateRect(state->hwnd, nullptr, TRUE);
    return;
  }
  const std::wstring dir = std::wstring(temp) + L"FluxPhrase-update";
  CreateDirectoryW(dir.c_str(), nullptr);
  const std::wstring path =
      dir + L"\\FluxPhrase-" + state->update_version + L"-setup.exe";
  state->update_status = UpdateStatus::kDownloading;
  state->update_error.clear();
  state->update_progress = -1;
  ++state->update_gen;
  if (state->update_gen == 0) state->update_gen = 1;
  const UINT gen = state->update_gen;
  const HWND hwnd = state->hwnd;
  const std::wstring url = state->update_url;
  const std::wstring expected = state->update_sha256;
  InvalidateRect(hwnd, nullptr, TRUE);
  std::thread([hwnd, gen, url, path, expected]() {
    auto* out = new UpdateDownloadOutcome();
    out->path = path;
    std::wstring err;
    if (!DownloadToFile(url, path, hwnd, gen, &err)) {
      out->error = err;
    } else {
      std::wstring digest;
      if (!Sha256FileHex(path, &digest) || !EqualsIgnoreCase(digest, expected)) {
        DeleteFileW(path.c_str());
        out->error = Tr(L"更新文件校验失败（SHA-256 不匹配）");
      } else {
        out->ok = true;
      }
    }
    if (!PostMessageW(hwnd, kMsgUpdateDownloadDone, static_cast<WPARAM>(gen),
                      reinterpret_cast<LPARAM>(out))) {
      delete out;
    }
  }).detach();
}

// 父窗绘白底＋页眉标签条（设置｜关于）；关于页全自绘；设置页标签/脚线为子控件。
// 数据页的动作按钮：主按钮 = 强调色实心，次按钮 = 白底描边（与卡片「取消」按钮同风格）。
void DrawDataButton(SettingsDialogState* state, HDC dc, const RECT& rect, const wchar_t* label,
                    bool primary) {
  const int radius = Scale(8, state->dpi);
  if (primary) {
    fluxui::FillRoundRect(dc, rect, radius, fluxui::kAccent);
  } else {
    HPEN pen = CreatePen(PS_SOLID, 1, fluxui::kCancelBorder);
    HGDIOBJ old_pen = SelectObject(dc, pen);
    HGDIOBJ old_brush = SelectObject(dc, GetStockObject(NULL_BRUSH));
    RoundRect(dc, rect.left, rect.top, rect.right, rect.bottom, radius * 2, radius * 2);
    SelectObject(dc, old_brush);
    SelectObject(dc, old_pen);
    DeleteObject(pen);
  }
  HGDIOBJ old_font = SelectObject(dc, state->button_font);
  SetBkMode(dc, TRANSPARENT);
  SetTextColor(dc, primary ? RGB(255, 255, 255) : fluxui::kTextPrimary);
  RECT rc = rect;
  DrawTextW(dc, label, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
  SelectObject(dc, old_font);
}

// 整机迁移包导入后把设置卡各控件刷成新值：否则用户随后点「保存」会用旧字段覆盖新设置。
void ApplyRefreshedConfig(SettingsDialogState* state, const fluxphrase::config::Config& cfg) {
  if (state == nullptr) return;
  const int mode_index = (cfg.inject_mode == L"sendinput") ? 1 : 0;
  if (state->mode != nullptr) SendMessageW(state->mode, CB_SETCURSEL, mode_index, 0);
  int level_index = static_cast<int>(cfg.log_level);
  if (level_index < 0) level_index = 0;
  if (level_index > 3) level_index = 3;
  if (state->level != nullptr) SendMessageW(state->level, CB_SETCURSEL, level_index, 0);
  int language_index = 0;
  if (cfg.language.rfind(L"zh", 0) == 0) {
    language_index = 1;
  } else if (cfg.language.rfind(L"en", 0) == 0) {
    language_index = 2;
  }
  if (state->language != nullptr) {
    SendMessageW(state->language, CB_SETCURSEL, language_index, 0);
  }
  // 热键：恢复值即新值；不算「用户改了热键」，否则 Esc 会误判成待放弃的编辑。
  state->seed_hotkey = cfg.hotkey.empty()
                           ? std::wstring(fluxphrase::config::DefaultHotkeyText())
                           : cfg.hotkey;
  state->hotkey_text = state->seed_hotkey;
  state->hotkey_capturing = false;
  state->hotkey_dirty = false;
  if (state->hotkey != nullptr) {
    SetWindowTextW(state->hotkey, state->seed_hotkey.c_str());
  }
  state->autostart_enabled = cfg.autostart;
  if (state->autostart != nullptr) InvalidateRect(state->autostart, nullptr, TRUE);
}

void PaintCard(SettingsDialogState* state, HWND hwnd) {
  PAINTSTRUCT ps{};
  HDC dc = BeginPaint(hwnd, &ps);
  RECT client{};
  GetClientRect(hwnd, &client);
  FillRect(dc, &client, state->bg_brush);
  RECT header{0, 0, client.right, Scale(46, state->dpi)};
  HGDIOBJ old_font = SelectObject(dc, state->title_font);
  SetBkMode(dc, TRANSPARENT);
  // 标签条：激活页深色＋强调色下划线，非激活页次级色。
  const bool on_settings = state->page == 0;
  const bool on_data = state->page == 1;
  const bool on_about = state->page == 2;
  SetTextColor(dc, on_settings ? fluxui::kTextPrimary : fluxui::kTextSecondary);
  DrawTextW(dc, Tr(L"设置"), -1, &state->tab_settings,
            DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
  SetTextColor(dc, on_data ? fluxui::kTextPrimary : fluxui::kTextSecondary);
  DrawTextW(dc, Tr(L"数据"), -1, &state->tab_data,
            DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
  SetTextColor(dc, on_about ? fluxui::kTextPrimary : fluxui::kTextSecondary);
  DrawTextW(dc, Tr(L"关于"), -1, &state->tab_about,
            DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
  const RECT& active = on_settings ? state->tab_settings
                                   : (on_data ? state->tab_data : state->tab_about);
  fluxui::DrawLine(dc, active.left, header.bottom - 2, active.right, header.bottom - 2,
                   fluxui::kAccent);
  SelectObject(dc, old_font);
  fluxui::DrawLine(dc, 0, header.bottom, client.right, header.bottom, fluxui::kSelection);
  if (state->page == 1) {
    // 数据页：短语库与设置的备份 / 恢复入口（整页自绘）。
    const int data_pad = Scale(24, state->dpi);
    HGDIOBJ old_data = SelectObject(dc, state->font);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, fluxui::kTextPrimary);
    RECT data_title{data_pad, Scale(62, state->dpi), client.right - data_pad,
                    Scale(82, state->dpi)};
    DrawTextW(dc, Tr(L"导入 / 导出"), -1, &data_title,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    SetTextColor(dc, fluxui::kTextSecondary);
    RECT data_note1{data_pad, Scale(192, state->dpi), client.right - data_pad,
                     Scale(228, state->dpi)};
    DrawTextW(dc, Tr(L"整机迁移包把短语库和应用设置打包成一个文件，换机后导入即可一键恢复。"), -1,
              &data_note1, DT_LEFT | DT_TOP | DT_WORDBREAK | DT_NOPREFIX);
    RECT data_note2{data_pad, Scale(232, state->dpi), client.right - data_pad,
                     Scale(268, state->dpi)};
    DrawTextW(dc, Tr(L"只导入短语库则只合并短语，不动任何设置。"), -1, &data_note2,
              DT_LEFT | DT_TOP | DT_WORDBREAK | DT_NOPREFIX);
    DrawDataButton(state, dc, state->data_export_library, Tr(L"导出短语库"), false);
    DrawDataButton(state, dc, state->data_import_library, Tr(L"导入短语库"), false);
    DrawDataButton(state, dc, state->data_export_migration, Tr(L"导出整机迁移包"), true);
    DrawDataButton(state, dc, state->data_import_migration, Tr(L"导入整机迁移包"), true);
    SelectObject(dc, old_data);
  }
  if (state->page == 2) {
    // 关于页：名称、版本、GitHub 链接、版权。
    const int pad = Scale(24, state->dpi);
    HGDIOBJ old_about = SelectObject(dc, state->about_font);
    SetTextColor(dc, fluxui::kTextPrimary);
    RECT name_rc{pad, Scale(66, state->dpi), client.right - pad, Scale(96, state->dpi)};
    DrawTextW(dc, L"FluxPhrase", -1, &name_rc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    SelectObject(dc, old_about);
    HGDIOBJ old_body = SelectObject(dc, state->font);
    SetTextColor(dc, fluxui::kTextSecondary);
    RECT ver_rc{pad, Scale(104, state->dpi), client.right - pad, Scale(124, state->dpi)};
    const std::wstring ver = std::wstring(Tr(L"版本")) + L"  " + fluxmanager::kVersion;
    DrawTextW(dc, ver.c_str(), -1, &ver_rc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    RECT gh_label{pad, Scale(142, state->dpi), client.right - pad, Scale(160, state->dpi)};
    DrawTextW(dc, Tr(L"GitHub 仓库"), -1, &gh_label,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    // 链接：强调色＋下划线，命中区 link_rect 已在 Layout 赋值。
    SetTextColor(dc, fluxui::kAccent);
    const wchar_t* link = L"github.com/kizemo/fluxphrase";
    RECT link_rc = state->link_rect;
    DrawTextW(dc, link, -1, &link_rc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    SIZE link_size{};
    GetTextExtentPoint32W(dc, link, lstrlenW(link), &link_size);
    fluxui::DrawLine(dc, link_rc.left, link_rc.bottom - 2,
                     link_rc.left + link_size.cx, link_rc.bottom - 2, fluxui::kAccent);
    SetTextColor(dc, fluxui::kTextSecondary);
    RECT copy_rc{pad, Scale(202, state->dpi), client.right - pad, Scale(222, state->dpi)};
    DrawTextW(dc, L"MIT License · © 2026 Kizemo", -1, &copy_rc,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    // 手动检查更新：状态文字 +「检查更新 / 更新」按钮（不自动检查）。
    SetTextColor(dc, state->update_status == UpdateStatus::kFailed ? fluxui::kError
                                                                  : fluxui::kTextSecondary);
    const std::wstring status_text = UpdateStatusText(state);
    if (!status_text.empty()) {
      RECT status_rc{pad, Scale(236, state->dpi), client.right - pad, Scale(258, state->dpi)};
      DrawTextW(dc, status_text.c_str(), -1, &status_rc,
                DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
    }
    DrawUpdateButton(state, dc);
    SelectObject(dc, old_body);
  }
  EndPaint(hwnd, &ps);
}

void DrawDialogButton(SettingsDialogState* state, const DRAWITEMSTRUCT* dis) {
  if (dis == nullptr) return;
  RECT rc = dis->rcItem;
  const int radius = Scale(8, state->dpi);
  const bool is_ok = dis->CtlID == IDOK;
  if (is_ok) {
    fluxui::FillRoundRect(dis->hDC, rc, radius, fluxui::kAccent);
  } else {
    FillRect(dis->hDC, &rc, state->bg_brush);
    HPEN pen = CreatePen(PS_SOLID, 1, fluxui::kCancelBorder);
    HGDIOBJ old_pen = SelectObject(dis->hDC, pen);
    HGDIOBJ old_brush = SelectObject(dis->hDC, GetStockObject(NULL_BRUSH));
    RoundRect(dis->hDC, rc.left, rc.top, rc.right, rc.bottom, radius * 2, radius * 2);
    SelectObject(dis->hDC, old_brush);
    SelectObject(dis->hDC, old_pen);
    DeleteObject(pen);
  }
  HGDIOBJ old_font = SelectObject(dis->hDC, state->button_font);
  SetBkMode(dis->hDC, TRANSPARENT);
  SetTextColor(dis->hDC, is_ok ? RGB(255, 255, 255) : fluxui::kTextPrimary);
  DrawTextW(dis->hDC, is_ok ? Tr(L"保存") : Tr(L"取消"), -1, &rc,
            DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
  SelectObject(dis->hDC, old_font);
}

LRESULT HandleMessage(SettingsDialogState* state, HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
  switch (msg) {
    case WM_CREATE:
      state->hwnd = hwnd;
      state->bg_brush = CreateSolidBrush(RGB(255, 255, 255));
      state->field_brush = CreateSolidBrush(fluxui::kWindowBg);
      state->divider_brush = CreateSolidBrush(fluxui::kDivider);
      state->font = fluxui::MakeFont(state->dpi, 13);
      state->title_font = fluxui::MakeFont(state->dpi, 14, FW_SEMIBOLD);
      state->label_font = fluxui::MakeFont(state->dpi, 11, FW_SEMIBOLD);
      state->button_font = fluxui::MakeFont(state->dpi, 13, FW_SEMIBOLD);
      state->about_font = fluxui::MakeFont(state->dpi, 20, FW_SEMIBOLD);
      CreateChildren(state);
      ApplyFont(state);
      Layout(state);
      if (state->mode != nullptr) SetFocus(state->mode);
      return 0;

    case WM_SIZE:
      Layout(state);
      state->shadow.Sync();
      return 0;

    case WM_MOVE:
      state->shadow.Sync();
      return 0;

    case WM_SHOWWINDOW:
      state->shadow.OnShow(wp != 0);
      return 0;

    // M3c Task 4：延迟建阴影（理由见 CardShadow.h 的 kShadowSyncMessage 注释）。
    case fluxshadow::kShadowSyncMessage:
      state->shadow.Sync(true);
      return 0;

    case WM_ERASEBKGND:
      return 1;

    case WM_PAINT:
      PaintCard(state, hwnd);
      return 0;

    case WM_COMMAND: {
      const int id = LOWORD(wp);
      if (id == IDOK) {
        TryAccept(state);
        return 0;
      }
      if (id == IDCANCEL) {
        // 装机取证推翻了「键盘 Esc ⇒ IDCANCEL 且 lParam==0」的假设：真机上
        // IsDialogMessageW 发出的那条 WM_COMMAND 的 lParam 不保证为 0（疑似直接
        // 点击取消按钮），无法凭 lParam 区分键盘 Esc 与「取消」按钮点击。权威拦截
        // 在模态循环的原始 WM_KEYDOWN 处（见 ShowSettingsDialog）；这里 lp==0 只
        // 兜底合成消息。「取消」按钮点击（lParam==按钮句柄）仍按原语义整卡关闭。
        if (lp == 0 && HotkeyEditPending(state)) {
          AbandonHotkeyEdit(state);
          SetFocus(state->hotkey);
          return 0;
        }
        state->done = true;
        return 0;
      }
      if (id == kIdAutostart) {
        state->autostart_enabled = !state->autostart_enabled;
        InvalidateRect(state->autostart, nullptr, TRUE);
        return 0;
      }
      break;
    }

    case WM_MEASUREITEM: {
      // 同 PhraseDialog / CategoryDialog：owner-draw 组合框的下拉项高度只认
      // WM_MEASUREITEM，CB_SETITEMHEIGHT(-1, …) 管的是选中栏。
      auto* mis = reinterpret_cast<MEASUREITEMSTRUCT*>(lp);
      if (mis != nullptr && mis->CtlType == ODT_COMBOBOX) {
        mis->itemHeight = static_cast<UINT>(Scale(30, state->dpi));
        return TRUE;
      }
      break;
    }

    case WM_DRAWITEM: {
      const auto* dis = reinterpret_cast<const DRAWITEMSTRUCT*>(lp);
      if (dis != nullptr && (dis->CtlID == IDOK || dis->CtlID == IDCANCEL)) {
        DrawDialogButton(state, dis);
        return TRUE;
      }
      if (dis != nullptr && dis->CtlID == kIdAutostart) {
        DrawAutostartToggle(state, dis);
        return TRUE;
      }
      if (fluxui::HandleComboDrawItem(dis, state->font, state->dpi,
                                      dis != nullptr && dis->hwndItem != nullptr &&
                                          IsWindowEnabled(dis->hwndItem))) {
        return TRUE;
      }
      break;
    }

    case WM_LBUTTONDOWN: {
      const POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
      if (PtInRect(&state->tab_settings, pt)) {
        SetPage(state, 0);
        return 0;
      }
      if (PtInRect(&state->tab_data, pt)) {
        SetPage(state, 1);
        return 0;
      }
      if (PtInRect(&state->tab_about, pt)) {
        SetPage(state, 2);
        return 0;
      }
      if (state->page == 1) {
        // 数据页：四个动作按钮（整页自绘，命中区在 Layout 里赋值）。
        DataAction action = DataAction::kNone;
        if (PtInRect(&state->data_export_library, pt)) {
          action = DataAction::kExportLibrary;
        } else if (PtInRect(&state->data_import_library, pt)) {
          action = DataAction::kImportLibrary;
        } else if (PtInRect(&state->data_export_migration, pt)) {
          action = DataAction::kExportMigration;
        } else if (PtInRect(&state->data_import_migration, pt)) {
          action = DataAction::kImportMigration;
        }
        if (action != DataAction::kNone) {
          if (state->data_action) {
            DataActionContext ctx;
            state->data_action(action, hwnd, &ctx);
            if (ctx.refreshed_changed) {
              ApplyRefreshedConfig(state, ctx.refreshed);
              InvalidateRect(hwnd, nullptr, TRUE);
            }
          }
          return 0;
        }
      }
      if (state->page == 2 && PtInRect(&state->link_rect, pt)) {
        ShellExecuteW(nullptr, L"open", L"https://github.com/kizemo/fluxphrase", nullptr,
                      nullptr, SW_SHOWNORMAL);
        return 0;
      }
      if (state->page == 2 && PtInRect(&state->update_rect, pt)) {
        if (UpdateButtonEnabled(state)) {
          if (state->update_status == UpdateStatus::kAvailable ||
              (state->update_status == UpdateStatus::kFailed &&
               UpdateCanRetryDownload(state))) {
            StartUpdateDownload(state);
          } else {
            StartUpdateCheck(state);
          }
        }
        return 0;
      }
      break;
    }

    case kMsgUpdateCheckDone: {
      auto* out = reinterpret_cast<UpdateCheckOutcome*>(lp);
      if (out != nullptr) {
        if (wp == state->update_gen && state->update_status == UpdateStatus::kChecking) {
          if (!out->ok) {
            state->update_status = UpdateStatus::kFailed;
            state->update_error = out->error;
          } else if (CompareVersions(out->version, fluxmanager::kVersion) > 0) {
            state->update_status = UpdateStatus::kAvailable;
            state->update_version = out->version;
            state->update_url = out->url;
            state->update_sha256 = out->sha256;
            state->update_error.clear();
          } else {
            state->update_status = UpdateStatus::kUpToDate;
            state->update_version.clear();
            state->update_url.clear();
            state->update_sha256.clear();
            state->update_error.clear();
          }
        }
        delete out;
      }
      if (state->page == 2) InvalidateRect(hwnd, nullptr, TRUE);
      return 0;
    }

    case kMsgUpdateDownloadDone: {
      auto* out = reinterpret_cast<UpdateDownloadOutcome*>(lp);
      if (out != nullptr) {
        if (wp == state->update_gen && state->update_status == UpdateStatus::kDownloading) {
          if (!out->ok) {
            state->update_status = UpdateStatus::kFailed;
            state->update_error = out->error;
          } else {
            state->update_status = UpdateStatus::kDownloaded;
            state->update_path = out->path;
            state->update_error.clear();
            InvalidateRect(hwnd, nullptr, TRUE);
            UpdateWindow(hwnd);
            // 静默启动已有 NSIS 安装程序（任务结束会 taskkill 旧进程并覆盖文件）。
            const HINSTANCE launched = ShellExecuteW(hwnd, L"runas",
                                                    state->update_path.c_str(), L"/S",
                                                    nullptr, SW_SHOWNORMAL);
            if (reinterpret_cast<INT_PTR>(launched) <= 32) {
              state->update_status = UpdateStatus::kFailed;
              state->update_error = Tr(L"无法启动安装程序（可能已取消管理员授权）");
            } else {
              state->result.exit_for_update = true;
              state->done = true;
            }
          }
        }
        delete out;
      }
      if (state->page == 2) InvalidateRect(hwnd, nullptr, TRUE);
      return 0;
    }

    case kMsgUpdateProgress: {
      if (wp == state->update_gen && state->update_status == UpdateStatus::kDownloading) {
        state->update_progress = static_cast<int>(lp);
        InvalidateRect(hwnd, nullptr, TRUE);
      }
      return 0;
    }

    case WM_KEYDOWN:
      if (wp == VK_ESCAPE) {
        // 与 IDCANCEL 分支同口径：有未提交的热键修改时 Esc 只放弃修改，不关卡片。
        if (HotkeyEditPending(state)) {
          AbandonHotkeyEdit(state);
          SetFocus(state->hotkey);
          return 0;
        }
        state->done = true;
        return 0;
      }
      break;

    case WM_CLOSE:
      state->done = true;  // 视同取消；窗口由模态循环收尾销毁
      return 0;

    case WM_CTLCOLORLISTBOX: {
      // 自绘列表项之外的系统底色也压成白，保持 Cupertino 观感。
      return reinterpret_cast<LRESULT>(state->bg_brush);
    }

    case WM_CTLCOLOREDIT: {
      HDC dc = reinterpret_cast<HDC>(wp);
      SetBkColor(dc, fluxui::kWindowBg);
      SetTextColor(dc, fluxui::kTextPrimary);
      return reinterpret_cast<LRESULT>(state->field_brush);
    }

    case WM_CTLCOLORSTATIC: {
      HDC dc = reinterpret_cast<HDC>(wp);
      const HWND ctl = reinterpret_cast<HWND>(lp);
      if (ctl == state->footer_line) {
        return reinterpret_cast<LRESULT>(state->divider_brush);
      }
      // 冲突/非法提醒：红字。
      if (ctl == state->hotkey_warn) {
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, fluxui::kError);
        return reinterpret_cast<LRESULT>(state->bg_brush);
      }
      // ES_READONLY 编辑框发 WM_CTLCOLORSTATIC 而非 WM_CTLCOLOREDIT：同样灰填充。
      if (ctl == state->hotkey || ctl == state->dir) {
        SetBkColor(dc, fluxui::kWindowBg);
        SetTextColor(dc, fluxui::kTextPrimary);
        return reinterpret_cast<LRESULT>(state->field_brush);
      }
      SetBkMode(dc, TRANSPARENT);
      SetTextColor(dc, fluxui::kTextSecondary);
      return reinterpret_cast<LRESULT>(state->bg_brush);
    }

    case WM_DESTROY:
      state->shadow.Destroy();
      if (state->hotkey != nullptr) {
        RemoveWindowSubclass(state->hotkey, HotkeySubclassProc, 3103);
      }
      if (state->font != nullptr) { DeleteObject(state->font); state->font = nullptr; }
      if (state->title_font != nullptr) { DeleteObject(state->title_font); state->title_font = nullptr; }
      if (state->label_font != nullptr) { DeleteObject(state->label_font); state->label_font = nullptr; }
      if (state->button_font != nullptr) { DeleteObject(state->button_font); state->button_font = nullptr; }
      if (state->about_font != nullptr) { DeleteObject(state->about_font); state->about_font = nullptr; }
      if (state->bg_brush != nullptr) { DeleteObject(state->bg_brush); state->bg_brush = nullptr; }
      if (state->field_brush != nullptr) { DeleteObject(state->field_brush); state->field_brush = nullptr; }
      if (state->divider_brush != nullptr) { DeleteObject(state->divider_brush); state->divider_brush = nullptr; }
      state->hwnd = nullptr;
      state->done = true;
      return 0;

    default:
      break;
  }
  return DefWindowProcW(hwnd, msg, wp, lp);
}

LRESULT CALLBACK DialogProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
  SettingsDialogState* state = nullptr;
  if (msg == WM_NCCREATE) {
    const auto* create = reinterpret_cast<const CREATESTRUCTW*>(lp);
    state = static_cast<SettingsDialogState*>(create->lpCreateParams);
    if (state != nullptr) {
      state->hwnd = hwnd;
      SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(state));
    }
  } else {
    state = reinterpret_cast<SettingsDialogState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
  }
  if (state != nullptr) return HandleMessage(state, hwnd, msg, wp, lp);
  return DefWindowProcW(hwnd, msg, wp, lp);
}

void RegisterDialogClass(HINSTANCE instance) {
  WNDCLASSEXW wc{};
  wc.cbSize = static_cast<UINT>(sizeof(wc));
  wc.lpfnWndProc = &DialogProc;
  wc.hInstance = instance;
  wc.style = 0;  // M5 阴影残留修复：去掉系统方形阴影，卡片阴影由 fluxshadow::Shadow 自绘
  wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  wc.hbrBackground = nullptr;
  wc.lpszClassName = kSettingsDialogClass;
  RegisterClassExW(&wc);  // 已注册（ERROR_CLASS_ALREADY_EXISTS）时忽略
}

}  // namespace

bool ShowSettingsDialog(HWND owner, int dpi, const fluxphrase::config::Config& cfg,
                        const std::wstring& data_dir, const HotkeyTestFn& hotkey_test,
                        const DataActionFn& data_action, bool hotkey_active,
                        SettingsDialogResult* out) {
  if (out != nullptr) {
    out->accepted = false;
    out->inject_mode = cfg.inject_mode;
    out->log_level = cfg.log_level;
    out->hotkey = cfg.hotkey;
    out->language = cfg.language;
    out->autostart = cfg.autostart;
    out->exit_for_update = false;
  }
  // 2026-12-31 修：owner 允许为空。托盘「设置」在管理器窗口尚未创建时 owner 为空，
  // 旧写法直接 return false ⇒ 新装用户从托盘点「设置」毫无反应，也到不了「关于」页，
  // 「检查更新」入口等于不存在。现在改为：无 owner 时以工作区居中、窗口无父窗口。
  const bool has_owner = owner != nullptr && IsWindow(owner);
  if (dpi <= 0) dpi = 96;
  // 无 owner（托盘「设置」路径）：调用方传进来的是管理器窗口的 dpi，而管理器窗口
  // 这时可能压根没创建（dpi_ 仍是 0 ⇒ 上面退回 96），设置卡就会按 96 缩放，在
  // 168 DPI 的屏幕上只有应有尺寸的 57%（2026-12-31 真机实测 client 420x504）。
  // 这里改用光标所在显示器的有效 DPI。
  if (!has_owner) {
    POINT cur{};
    GetCursorPos(&cur);
    const HMONITOR mon = MonitorFromPoint(cur, MONITOR_DEFAULTTONEAREST);
    const int monitor_dpi = MonitorDpi(mon);
    if (monitor_dpi > 0) dpi = monitor_dpi;
  }

  const HINSTANCE instance =
      has_owner ? reinterpret_cast<HINSTANCE>(GetWindowLongPtrW(owner, GWLP_HINSTANCE))
                : GetModuleHandleW(nullptr);
  RegisterDialogClass(instance);

  SettingsDialogState state;
  state.dpi = dpi;
  state.update_gen = static_cast<UINT>(GetTickCount());
  state.seed_mode_index = (cfg.inject_mode == L"sendinput") ? 1 : 0;
  state.seed_level_index = static_cast<int>(cfg.log_level);
  if (state.seed_level_index < 0 || state.seed_level_index > 3) state.seed_level_index = 3;
  state.seed_hotkey = cfg.hotkey.empty()
                          ? std::wstring(fluxphrase::config::DefaultHotkeyText())
                          : cfg.hotkey;
  state.hotkey_text = state.seed_hotkey;
  state.hotkey_test = hotkey_test;
  state.data_action = data_action;
  state.hotkey_active = hotkey_active;
  state.seed_dir = data_dir;
  // auto ⇒ 0；zh* ⇒ 1；en* ⇒ 2（与 CreateChildren 的 CB_ADDSTRING 顺序一致）。
  state.seed_language_index = 0;
  if (cfg.language.rfind(L"zh", 0) == 0) {
    state.seed_language_index = 1;
  } else if (cfg.language.rfind(L"en", 0) == 0) {
    state.seed_language_index = 2;
  }
  state.result.inject_mode = cfg.inject_mode;
  state.result.log_level = cfg.log_level;
  state.result.hotkey = state.seed_hotkey;
  state.result.language = cfg.language;
  state.result.autostart = cfg.autostart;
  state.autostart_enabled = cfg.autostart;

  const DWORD style = WS_POPUP | WS_CLIPCHILDREN;
  const DWORD exstyle = 0;
  const int width = Scale(420, dpi);
  const int height = Scale(504, dpi);
  int x = 0;
  int y = 0;
  if (has_owner) {
    RECT owner_rect{};
    if (!GetWindowRect(owner, &owner_rect)) owner_rect = RECT{0, 0, 0, 0};
    x = owner_rect.left + ((owner_rect.right - owner_rect.left) - width) / 2;
    y = owner_rect.top + ((owner_rect.bottom - owner_rect.top) - height) / 2;
  } else {
    // 无 owner（托盘「设置」路径）：落在光标所在显示器的工作区中央。
    POINT cur{};
    GetCursorPos(&cur);
    HMONITOR mon = MonitorFromPoint(cur, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    RECT work{};
    if (mon != nullptr && GetMonitorInfoW(mon, &mi)) {
      work = mi.rcWork;
    } else if (!SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0)) {
      work = RECT{0, 0, 1920, 1080};
    }
    x = work.left + ((work.right - work.left) - width) / 2;
    y = work.top + ((work.bottom - work.top) - height) / 2;
  }

  if (has_owner) EnableWindow(owner, FALSE);
  state.hwnd = CreateWindowExW(exstyle, kSettingsDialogClass, Tr(L"设置"), style, x, y, width, height,
                               has_owner ? owner : nullptr, nullptr, instance, &state);
  if (state.hwnd == nullptr) {
    if (has_owner) EnableWindow(owner, TRUE);
    return false;
  }
  state.shadow.Create(state.hwnd, 12);  // M3c Task 4: card drop shadow
  SetWindowRgn(state.hwnd,
               CreateRoundRectRgn(0, 0, width + 1, height + 1, Scale(12, dpi) * 2,
                                  Scale(12, dpi) * 2),
               TRUE);
  // 打开时当前热键就没生效（被别的程序占用）⇒ 直接红字提醒。
  if (!hotkey_active) {
    ShowHotkeyWarning(&state, Tr(L"当前全局热键未生效（已被其他程序占用），请重新设置"));
  }

  ShowWindow(state.hwnd, SW_SHOW);
  SetForegroundWindow(state.hwnd);
  if (state.mode != nullptr) SetFocus(state.mode);

  MSG msg{};
  while (!state.done) {
    const BOOL got = GetMessageW(&msg, nullptr, 0, 0);
    if (got <= 0) {
      PostQuitMessage(0);
      break;
    }
    // Esc 必须在原始按键处裁决：IsDialogMessageW 会把它翻成 IDCANCEL，而装机
    // 取证证实那条 WM_COMMAND 的 lParam 不可靠，无法区分键盘与「取消」按钮。
    // 有未提交的热键修改 ⇒ 只放弃修改不关卡；没有 ⇒ 走原路径取消整卡。
    if (msg.message == WM_KEYDOWN && msg.wParam == VK_ESCAPE &&
        (msg.hwnd == state.hwnd || IsChild(state.hwnd, msg.hwnd)) &&
        HotkeyEditPending(&state)) {
      AbandonHotkeyEdit(&state);
      if (state.hotkey != nullptr) SetFocus(state.hotkey);
      continue;
    }
    if (!IsDialogMessageW(state.hwnd, &msg)) {
      TranslateMessage(&msg);
      DispatchMessageW(&msg);
    }
  }

  if (state.hwnd != nullptr && IsWindow(state.hwnd)) DestroyWindow(state.hwnd);
  state.hwnd = nullptr;

  if (IsWindow(owner)) {
    EnableWindow(owner, TRUE);
    SetActiveWindow(owner);
  }
  if (out != nullptr) *out = state.result;
  return state.result.accepted;
}

}  // namespace fluxphrase::app
