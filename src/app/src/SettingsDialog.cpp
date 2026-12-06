#include "SettingsDialog.h"

#include <commctrl.h>

#include <string>

#include "UiTheme.h"

namespace fluxphrase::app {

namespace {

constexpr wchar_t kSettingsDialogClass[] = L"FluxPhraseSettingsDialog";

constexpr int kIdMode = 3101;
constexpr int kIdLevel = 3102;
constexpr int kIdHotkey = 3103;
constexpr int kIdDir = 3104;

struct SettingsDialogState {
  HWND hwnd = nullptr;
  HWND mode_label = nullptr;
  HWND mode = nullptr;
  HWND level_label = nullptr;
  HWND level = nullptr;
  HWND hotkey_label = nullptr;
  HWND hotkey = nullptr;
  HWND dir_label = nullptr;
  HWND dir = nullptr;
  HWND ok = nullptr;
  HWND cancel = nullptr;
  HWND footer_line = nullptr;
  HFONT font = nullptr;
  HFONT title_font = nullptr;
  HFONT label_font = nullptr;
  HFONT button_font = nullptr;
  HBRUSH bg_brush = nullptr;
  HBRUSH field_brush = nullptr;
  HBRUSH divider_brush = nullptr;
  int footer_top = 0;
  int dpi = 96;
  bool done = false;
  int seed_mode_index = 0;
  int seed_level_index = 3;
  std::wstring seed_hotkey;
  std::wstring seed_dir;
  SettingsDialogResult result;
};

int Scale(int value, int dpi) { return MulDiv(value, dpi, 96); }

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

  // 卡片几何（逻辑 px@96dpi，客户 420×364）：页眉 46 / 上屏方式标签 60 组合 78 /
  // 日志级别标签 122 组合 140 / 热键标签 184 框 202 / 数据目录标签 246 框 264 / 脚线 308。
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
  if (state->hotkey_label != nullptr) {
    MoveWindow(state->hotkey_label, pad, Scale(184, state->dpi), inner_w, label_h, TRUE);
  }
  if (state->hotkey != nullptr) {
    MoveWindow(state->hotkey, pad, Scale(202, state->dpi), inner_w, field_h, TRUE);
  }
  if (state->dir_label != nullptr) {
    MoveWindow(state->dir_label, pad, Scale(246, state->dpi), inner_w, label_h, TRUE);
  }
  if (state->dir != nullptr) {
    MoveWindow(state->dir, pad, Scale(264, state->dpi), inner_w, field_h, TRUE);
  }
  state->footer_top = Scale(308, state->dpi);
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

void TryAccept(SettingsDialogState* state) {
  const LRESULT mode_sel = SendMessageW(state->mode, CB_GETCURSEL, 0, 0);
  const LRESULT level_sel = SendMessageW(state->level, CB_GETCURSEL, 0, 0);
  state->result.inject_mode = (mode_sel == 1) ? L"sendinput" : L"clipboard";
  int level_index = (level_sel == CB_ERR) ? 3 : static_cast<int>(level_sel);
  if (level_index < 0) level_index = 0;
  if (level_index > 3) level_index = 3;
  state->result.log_level = static_cast<fluxphrase::config::LogLevel>(level_index);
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
  const DWORD combo_style = base | WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST | CBS_HASSTRINGS;
  const DWORD readonly_style = base | ES_READONLY | ES_AUTOHSCROLL;

  // 组合框最先建（高矩形含下拉列表）；其余兄弟后建，天然在其上。
  state->mode = CreateWindowExW(0, WC_COMBOBOXW, L"", combo_style, 0, 0, 0, 0, state->hwnd,
                                id(kIdMode), instance, nullptr);
  state->level = CreateWindowExW(0, WC_COMBOBOXW, L"", combo_style, 0, 0, 0, 0, state->hwnd,
                                 id(kIdLevel), instance, nullptr);
  state->mode_label = CreateWindowExW(0, L"STATIC", L"上屏方式", base | SS_LEFT | SS_NOPREFIX,
                                      0, 0, 0, 0, state->hwnd, nullptr, instance, nullptr);
  state->level_label = CreateWindowExW(0, L"STATIC", L"日志级别", base | SS_LEFT | SS_NOPREFIX,
                                       0, 0, 0, 0, state->hwnd, nullptr, instance, nullptr);
  state->hotkey_label = CreateWindowExW(0, L"STATIC", L"唤出热键", base | SS_LEFT | SS_NOPREFIX,
                                        0, 0, 0, 0, state->hwnd, nullptr, instance, nullptr);
  state->hotkey = CreateWindowExW(0, L"EDIT", L"", readonly_style, 0, 0, 0, 0, state->hwnd,
                                  id(kIdHotkey), instance, nullptr);
  state->dir_label = CreateWindowExW(0, L"STATIC", L"数据目录", base | SS_LEFT | SS_NOPREFIX,
                                     0, 0, 0, 0, state->hwnd, nullptr, instance, nullptr);
  state->dir = CreateWindowExW(0, L"EDIT", L"", readonly_style, 0, 0, 0, 0, state->hwnd,
                               id(kIdDir), instance, nullptr);
  state->footer_line = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | SS_LEFT | SS_NOPREFIX,
                                       0, 0, 0, 0, state->hwnd, nullptr, instance, nullptr);
  state->ok = CreateWindowExW(0, L"BUTTON", L"保存",
                              base | WS_TABSTOP | BS_OWNERDRAW | BS_DEFPUSHBUTTON, 0, 0, 0, 0,
                              state->hwnd, id(IDOK), instance, nullptr);
  state->cancel = CreateWindowExW(0, L"BUTTON", L"取消", base | WS_TABSTOP | BS_OWNERDRAW, 0, 0,
                                  0, 0, state->hwnd, id(IDCANCEL), instance, nullptr);
  // 双 combo z 序：先压 level（后建）再压 mode（先建）⇒ mode 最底、level 在其上、
  // 两者均在其余兄弟之下，避免高矩形擦除覆盖兄弟控件。
  if (state->level != nullptr) {
    SetWindowPos(state->level, HWND_BOTTOM, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
  }
  if (state->mode != nullptr) {
    SetWindowPos(state->mode, HWND_BOTTOM, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
  }

  SendMessageW(state->mode, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"剪贴板粘贴"));
  SendMessageW(state->mode, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"逐字输入"));
  SendMessageW(state->mode, CB_SETCURSEL, static_cast<WPARAM>(state->seed_mode_index), 0);
  SendMessageW(state->level, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"debug"));
  SendMessageW(state->level, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"info"));
  SendMessageW(state->level, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"warn"));
  SendMessageW(state->level, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"error"));
  SendMessageW(state->level, CB_SETCURSEL, static_cast<WPARAM>(state->seed_level_index), 0);
  SetWindowTextW(state->hotkey, state->seed_hotkey.c_str());
  SetWindowTextW(state->dir, state->seed_dir.c_str());
}

void ApplyFont(SettingsDialogState* state) {
  const HWND body[] = {state->mode, state->level, state->hotkey, state->dir};
  for (HWND child : body) {
    if (child != nullptr && state->font != nullptr) {
      SendMessageW(child, WM_SETFONT, reinterpret_cast<WPARAM>(state->font), TRUE);
    }
  }
  const HWND labels[] = {state->mode_label, state->level_label, state->hotkey_label,
                         state->dir_label};
  for (HWND child : labels) {
    if (child != nullptr && state->label_font != nullptr) {
      SendMessageW(child, WM_SETFONT, reinterpret_cast<WPARAM>(state->label_font), TRUE);
    }
  }
}

// 父窗只绘白底＋页眉（标题居中＋下边线）；标签/脚线均为子控件，规避组合框高矩形裁剪。
void PaintCard(SettingsDialogState* state, HWND hwnd) {
  PAINTSTRUCT ps{};
  HDC dc = BeginPaint(hwnd, &ps);
  RECT client{};
  GetClientRect(hwnd, &client);
  FillRect(dc, &client, state->bg_brush);
  RECT header{0, 0, client.right, Scale(46, state->dpi)};
  HGDIOBJ old_font = SelectObject(dc, state->title_font);
  SetBkMode(dc, TRANSPARENT);
  SetTextColor(dc, fluxui::kTextPrimary);
  DrawTextW(dc, L"设置", -1, &header, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
  SelectObject(dc, old_font);
  fluxui::DrawLine(dc, 0, header.bottom, client.right, header.bottom, fluxui::kSelection);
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
  DrawTextW(dis->hDC, is_ok ? L"保存" : L"取消", -1, &rc,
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
      CreateChildren(state);
      ApplyFont(state);
      Layout(state);
      if (state->mode != nullptr) SetFocus(state->mode);
      return 0;

    case WM_SIZE:
      Layout(state);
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
        state->done = true;
        return 0;
      }
      break;
    }

    case WM_DRAWITEM: {
      const auto* dis = reinterpret_cast<const DRAWITEMSTRUCT*>(lp);
      if (dis != nullptr && (dis->CtlID == IDOK || dis->CtlID == IDCANCEL)) {
        DrawDialogButton(state, dis);
        return TRUE;
      }
      break;
    }

    case WM_KEYDOWN:
      if (wp == VK_ESCAPE) {
        state->done = true;
        return 0;
      }
      break;

    case WM_CLOSE:
      state->done = true;  // 视同取消；窗口由模态循环收尾销毁
      return 0;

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
      if (state->font != nullptr) { DeleteObject(state->font); state->font = nullptr; }
      if (state->title_font != nullptr) { DeleteObject(state->title_font); state->title_font = nullptr; }
      if (state->label_font != nullptr) { DeleteObject(state->label_font); state->label_font = nullptr; }
      if (state->button_font != nullptr) { DeleteObject(state->button_font); state->button_font = nullptr; }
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
  wc.style = CS_DROPSHADOW;
  wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  wc.hbrBackground = nullptr;
  wc.lpszClassName = kSettingsDialogClass;
  RegisterClassExW(&wc);  // 已注册（ERROR_CLASS_ALREADY_EXISTS）时忽略
}

}  // namespace

bool ShowSettingsDialog(HWND owner, int dpi, const fluxphrase::config::Config& cfg,
                        const std::wstring& data_dir, SettingsDialogResult* out) {
  if (out != nullptr) {
    out->accepted = false;
    out->inject_mode = cfg.inject_mode;
    out->log_level = cfg.log_level;
  }
  if (owner == nullptr || !IsWindow(owner)) return false;
  if (dpi <= 0) dpi = 96;

  const HINSTANCE instance =
      reinterpret_cast<HINSTANCE>(GetWindowLongPtrW(owner, GWLP_HINSTANCE));
  RegisterDialogClass(instance);

  SettingsDialogState state;
  state.dpi = dpi;
  state.seed_mode_index = (cfg.inject_mode == L"sendinput") ? 1 : 0;
  state.seed_level_index = static_cast<int>(cfg.log_level);
  if (state.seed_level_index < 0 || state.seed_level_index > 3) state.seed_level_index = 3;
  state.seed_hotkey = cfg.hotkey;
  state.seed_dir = data_dir;
  state.result.inject_mode = cfg.inject_mode;
  state.result.log_level = cfg.log_level;

  const DWORD style = WS_POPUP | WS_CLIPCHILDREN;
  const DWORD exstyle = 0;
  const int width = Scale(420, dpi);
  const int height = Scale(364, dpi);
  RECT owner_rect{};
  if (!GetWindowRect(owner, &owner_rect)) owner_rect = RECT{0, 0, 0, 0};
  const int x = owner_rect.left + ((owner_rect.right - owner_rect.left) - width) / 2;
  const int y = owner_rect.top + ((owner_rect.bottom - owner_rect.top) - height) / 2;

  EnableWindow(owner, FALSE);
  state.hwnd = CreateWindowExW(exstyle, kSettingsDialogClass, L"设置", style, x, y, width, height,
                               owner, nullptr, instance, &state);
  if (state.hwnd == nullptr) {
    EnableWindow(owner, TRUE);
    return false;
  }
  SetWindowRgn(state.hwnd,
               CreateRoundRectRgn(0, 0, width + 1, height + 1, Scale(12, dpi) * 2,
                                  Scale(12, dpi) * 2),
               TRUE);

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
