#include "fluxconfig/I18n.h"
#include "CategoryDialog.h"

#include <commctrl.h>

#include <algorithm>
#include <string>
#include <vector>

#include "UiSupport.h"
#include "UiTheme.h"
#include "CardShadow.h"
#include "fluxmanager/DialogLogic.h"

namespace fluxmanager {

namespace {

constexpr wchar_t kCategoryDialogClass[] = L"FluxPhraseCategoryDialog";

constexpr int kIdName = 3005;
constexpr int kIdParent = 3006;
constexpr int kIdError = 3004;

// 损坏数据可能形成环，限制递归深度。
constexpr int kMaxCategoryDepth = 32;

struct CategoryDialogState {
  HWND hwnd = nullptr;
  HWND name_label = nullptr;
  HWND name = nullptr;
  HWND parent_label = nullptr;
  HWND parent = nullptr;
  HWND error = nullptr;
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
  fluxshadow::Shadow shadow;  // M3c Task 4: card drop shadow
  bool editing = false;
  bool done = false;
  const phrasecore::Library* library = nullptr;
  int64_t self_id = 0;
  int64_t seed_parent_id = 0;
  std::wstring seed_name;
  std::vector<int64_t> parent_ids;
  CategoryDialogResult result;
};

int Scale(int value, int dpi) { return MulDiv(value, dpi, 96); }

std::wstring GetControlText(HWND control) {
  if (control == nullptr) return std::wstring();
  const int length = GetWindowTextLengthW(control);
  if (length <= 0) return std::wstring();
  std::vector<wchar_t> buffer(static_cast<size_t>(length) + 1, L'\0');
  GetWindowTextW(control, buffer.data(), length + 1);
  return std::wstring(buffer.data(), static_cast<size_t>(length));
}

// 与树同序：sort 再 id、深度优先、每级 2 个 U+3000；跳过自身。
void AddCategoryLevel(HWND combo, const phrasecore::Library& library, int64_t parent_id, int depth,
                      int64_t skip_id, std::vector<int64_t>* ids) {
  if (depth >= kMaxCategoryDepth) return;
  std::vector<const phrasecore::Category*> level;
  for (const phrasecore::Category& category : library.categories) {
    if (category.parent_id != parent_id) continue;
    if (category.id == skip_id) continue;
    level.push_back(&category);
  }
  std::sort(level.begin(), level.end(),
            [](const phrasecore::Category* a, const phrasecore::Category* b) {
              if (a->sort != b->sort) return a->sort < b->sort;
              return a->id < b->id;
            });
  for (const phrasecore::Category* category : level) {
    std::wstring label(static_cast<size_t>(depth) * 2, L'\u3000');
    label += category->name;
    const LRESULT index =
        SendMessageW(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label.c_str()));
    if (index == CB_ERR) continue;
    ids->push_back(category->id);
    AddCategoryLevel(combo, library, category->id, depth + 1, skip_id, ids);
  }
}

void FillParentCombo(CategoryDialogState* state) {
  if (state->parent == nullptr || state->library == nullptr) return;
  SendMessageW(state->parent, CB_RESETCONTENT, 0, 0);
  state->parent_ids.clear();
  SendMessageW(state->parent, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(Tr(L"（顶级）")));
  state->parent_ids.push_back(0);
  AddCategoryLevel(state->parent, *state->library, 0, 0, state->self_id, &state->parent_ids);

  size_t selected = 0;
  for (size_t i = 0; i < state->parent_ids.size(); ++i) {
    if (state->parent_ids[i] == state->seed_parent_id) {
      selected = i;
      break;
    }
  }
  SendMessageW(state->parent, CB_SETCURSEL, static_cast<WPARAM>(selected), 0);
}

int64_t SelectedParentId(const CategoryDialogState* state) {
  if (state->parent == nullptr) return 0;
  const LRESULT selected = SendMessageW(state->parent, CB_GETCURSEL, 0, 0);
  if (selected == CB_ERR) return 0;
  const size_t index = static_cast<size_t>(selected);
  if (index >= state->parent_ids.size()) return 0;
  return state->parent_ids[index];
}

void Layout(CategoryDialogState* state) {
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

  // 卡片几何（逻辑 px@96dpi，客户 420×250）：页眉 46 / 名称标签 60 框 78 /
  // 上级标签 122 组合 140 / 错误 176 / 脚线 194。
  if (state->name_label != nullptr) {
    MoveWindow(state->name_label, pad, Scale(60, state->dpi), inner_w, label_h, TRUE);
  }
  if (state->name != nullptr) {
    MoveWindow(state->name, pad, Scale(78, state->dpi), inner_w, field_h, TRUE);
  }
  if (state->parent_label != nullptr) {
    MoveWindow(state->parent_label, pad, Scale(122, state->dpi), inner_w, label_h, TRUE);
  }
  if (state->parent != nullptr) {
    SendMessageW(state->parent, CB_SETITEMHEIGHT, static_cast<WPARAM>(-1),
                 Scale(30, state->dpi));
    MoveWindow(state->parent, pad, Scale(140, state->dpi), inner_w, Scale(200, state->dpi),
               TRUE);
  }
  if (state->error != nullptr) {
    MoveWindow(state->error, pad, Scale(176, state->dpi), inner_w, Scale(16, state->dpi), TRUE);
  }
  state->footer_top = Scale(194, state->dpi);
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

void ShowError(CategoryDialogState* state, const std::wstring& message) {
  if (state->error == nullptr) return;
  SetWindowTextW(state->error, message.c_str());
  ShowWindow(state->error, message.empty() ? SW_HIDE : SW_SHOW);
}

// 危险/覆盖类确认：TaskDialogIndirect 失败退 MessageBoxW(MB_YESNO)。
bool Confirm(HWND owner, const wchar_t* instruction, const std::wstring& content) {
  TASKDIALOGCONFIG cfg{};
  cfg.cbSize = sizeof(cfg);
  cfg.hwndParent = owner;
  cfg.dwFlags = TDF_ALLOW_DIALOG_CANCELLATION;
  cfg.dwCommonButtons = TDCBF_YES_BUTTON | TDCBF_NO_BUTTON;
  cfg.pszWindowTitle = L"FluxPhrase";
  cfg.pszMainInstruction = instruction;
  cfg.pszContent = content.c_str();
  cfg.nDefaultButton = IDNO;
  int pressed = IDNO;
  if (SUCCEEDED(TaskDialogIndirect(&cfg, &pressed, nullptr, nullptr))) {
    return pressed == IDYES;
  }
  return MessageBoxW(owner, content.c_str(), instruction, MB_YESNO | MB_ICONWARNING) == IDYES;
}

void TryAccept(CategoryDialogState* state) {
  const std::wstring raw_name = GetControlText(state->name);
  std::wstring message;
  if (ValidateCategoryName(raw_name, &message) != FieldError::None) {
    ShowError(state, message);
    if (state->name != nullptr) SetFocus(state->name);
    return;
  }
  const std::wstring name = Trim(raw_name);
  const int64_t parent_id =
      state->editing ? state->seed_parent_id : SelectedParentId(state);

  if (state->library != nullptr &&
      IsDuplicateCategoryName(*state->library, parent_id, name, state->editing ? state->self_id : 0)) {
    const std::wstring text = Tr(L"同一父级下已存在名为「") + name + Tr(L"」的分类。仍要保存吗？");
    if (!Confirm(state->hwnd, Tr(L"分类名称重复"), text)) {
      ShowError(state, Tr(L"名称与同级分类重复"));
      if (state->name != nullptr) SetFocus(state->name);
      return;
    }
  }

  state->result.name = name;
  state->result.parent_id = parent_id;
  state->result.accepted = true;
  state->done = true;
}

void CreateChildren(CategoryDialogState* state) {
  if (state->hwnd == nullptr) return;
  const HINSTANCE instance =
      reinterpret_cast<HINSTANCE>(GetWindowLongPtrW(state->hwnd, GWLP_HINSTANCE));
  const auto id = [](int value) {
    return reinterpret_cast<HMENU>(static_cast<INT_PTR>(value));
  };
  const DWORD base = WS_CHILD | WS_VISIBLE;

  state->parent = CreateWindowExW(
      0, WC_COMBOBOXW, L"", base | WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST | CBS_HASSTRINGS | CBS_OWNERDRAWFIXED,
      0, 0, 0, 0, state->hwnd, id(kIdParent), instance, nullptr);
  state->name_label = CreateWindowExW(0, L"STATIC", Tr(L"名称"), base | SS_LEFT | SS_NOPREFIX,
                                      0, 0, 0, 0, state->hwnd, nullptr, instance, nullptr);
  state->name = CreateWindowExW(0, L"EDIT", L"",
                                base | WS_TABSTOP | ES_LEFT | ES_AUTOHSCROLL, 0, 0, 0, 0,
                                state->hwnd, id(kIdName), instance, nullptr);
  state->parent_label = CreateWindowExW(0, L"STATIC", Tr(L"父级分类"), base | SS_LEFT | SS_NOPREFIX,
                                        0, 0, 0, 0, state->hwnd, nullptr, instance, nullptr);
  state->error = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | SS_LEFT | SS_NOPREFIX, 0, 0, 0, 0,
                                 state->hwnd, id(kIdError), instance, nullptr);
  state->footer_line = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | SS_LEFT | SS_NOPREFIX,
                                       0, 0, 0, 0, state->hwnd, nullptr, instance, nullptr);
  state->ok = CreateWindowExW(0, L"BUTTON", Tr(L"保存"),
                              base | WS_TABSTOP | BS_OWNERDRAW | BS_DEFPUSHBUTTON, 0, 0, 0, 0,
                              state->hwnd, id(IDOK), instance, nullptr);
  state->cancel = CreateWindowExW(0, L"BUTTON", Tr(L"取消"), base | WS_TABSTOP | BS_OWNERDRAW, 0, 0,
                                  0, 0, state->hwnd, id(IDCANCEL), instance, nullptr);
  // CBS_DROPDOWNLIST 窗口矩形含下拉列表高度（原 200）；压到 z 序底，避免其擦除覆盖兄弟标签/字段。
  if (state->parent != nullptr) {
    SetWindowPos(state->parent, HWND_BOTTOM, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
  }

  SetWindowTextW(state->name, state->seed_name.c_str());
  FillParentCombo(state);
  // 无 ReparentCategory：编辑态父级只读（D-5）。
  if (state->editing && state->parent != nullptr) EnableWindow(state->parent, FALSE);
}

void ApplyFont(CategoryDialogState* state) {
  const HWND body[] = {state->name, state->parent, state->error};
  for (HWND child : body) {
    if (child != nullptr && state->font != nullptr) {
      SendMessageW(child, WM_SETFONT, reinterpret_cast<WPARAM>(state->font), TRUE);
    }
  }
  const HWND labels[] = {state->name_label, state->parent_label};
  for (HWND child : labels) {
    if (child != nullptr && state->label_font != nullptr) {
      SendMessageW(child, WM_SETFONT, reinterpret_cast<WPARAM>(state->label_font), TRUE);
    }
  }
}

// 父窗只绘白底＋页眉（标题居中＋下边线）；标签/脚线均为子控件，规避组合框高矩形裁剪。
void PaintCard(CategoryDialogState* state, HWND hwnd) {
  PAINTSTRUCT ps{};
  HDC dc = BeginPaint(hwnd, &ps);
  RECT client{};
  GetClientRect(hwnd, &client);
  FillRect(dc, &client, state->bg_brush);
  RECT header{0, 0, client.right, Scale(46, state->dpi)};
  HGDIOBJ old_font = SelectObject(dc, state->title_font);
  SetBkMode(dc, TRANSPARENT);
  SetTextColor(dc, fluxui::kTextPrimary);
  DrawTextW(dc, state->editing ? Tr(L"重命名分类") : Tr(L"新建分类"), -1, &header,
            DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
  SelectObject(dc, old_font);
  fluxui::DrawLine(dc, 0, header.bottom, client.right, header.bottom, fluxui::kSelection);
  EndPaint(hwnd, &ps);
}

void DrawDialogButton(CategoryDialogState* state, const DRAWITEMSTRUCT* dis) {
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

LRESULT HandleMessage(CategoryDialogState* state, HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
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
      if (state->name != nullptr) SetFocus(state->name);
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
        state->done = true;
        return 0;
      }
      break;
    }

    case WM_MEASUREITEM: {
      // 根因：组合框是 CBS_OWNERDRAWFIXED，CB_SETITEMHEIGHT(-1, …) 只设「选中栏」高度；
      // 下拉列表里每一项的高度来自 WM_MEASUREITEM。不处理它 ⇒ itemHeight 保持 0
      // ⇒ 展开后一项也画不出来（用户看到的就是「只有蓝色空框，没有选项」）。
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
      if (fluxui::HandleComboDrawItem(dis, state->font, state->dpi,
                                      dis != nullptr && dis->hwndItem != nullptr &&
                                          IsWindowEnabled(dis->hwndItem))) {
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
      SetBkMode(dc, TRANSPARENT);
      SetTextColor(dc, ctl == state->error ? fluxui::kError : fluxui::kTextSecondary);
      return reinterpret_cast<LRESULT>(state->bg_brush);
    }

    case WM_DESTROY:
      state->shadow.Destroy();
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
  CategoryDialogState* state = nullptr;
  if (msg == WM_NCCREATE) {
    const auto* create = reinterpret_cast<const CREATESTRUCTW*>(lp);
    state = static_cast<CategoryDialogState*>(create->lpCreateParams);
    if (state != nullptr) {
      state->hwnd = hwnd;
      SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(state));
    }
  } else {
    state = reinterpret_cast<CategoryDialogState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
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
  wc.lpszClassName = kCategoryDialogClass;
  RegisterClassExW(&wc);  // 已注册（ERROR_CLASS_ALREADY_EXISTS）时忽略
}

}  // namespace

bool ShowCategoryDialog(HWND owner, int dpi, bool editing, const phrasecore::Library& library,
                        int64_t self_id, const CategoryDialogSeed& seed,
                        CategoryDialogResult* result) {
  if (result != nullptr) {
    result->name = seed.name;
    result->parent_id = seed.parent_id;
    result->accepted = false;
  }
  if (owner == nullptr || !IsWindow(owner)) return false;
  if (dpi <= 0) dpi = 96;

  const HINSTANCE instance =
      reinterpret_cast<HINSTANCE>(GetWindowLongPtrW(owner, GWLP_HINSTANCE));
  RegisterDialogClass(instance);

  CategoryDialogState state;
  state.dpi = dpi;
  state.editing = editing;
  state.library = &library;
  state.self_id = self_id;
  state.seed_parent_id = seed.parent_id;
  state.seed_name = seed.name;
  state.result.name = seed.name;
  state.result.parent_id = seed.parent_id;

  const DWORD style = WS_POPUP | WS_CLIPCHILDREN;
  const DWORD exstyle = 0;
  const int width = Scale(420, dpi);
  const int height = Scale(250, dpi);
  RECT owner_rect{};
  if (!GetWindowRect(owner, &owner_rect)) owner_rect = RECT{0, 0, 0, 0};
  const int x = owner_rect.left + ((owner_rect.right - owner_rect.left) - width) / 2;
  const int y = owner_rect.top + ((owner_rect.bottom - owner_rect.top) - height) / 2;

  EnableWindow(owner, FALSE);
  state.hwnd = CreateWindowExW(exstyle, kCategoryDialogClass,
                               editing ? Tr(L"重命名分类") : Tr(L"新建分类"), style, x, y, width, height,
                               owner, nullptr, instance, &state);
  if (state.hwnd == nullptr) {
    EnableWindow(owner, TRUE);
    return false;
  }
  state.shadow.Create(state.hwnd, 12);  // M3c Task 4: card drop shadow
  SetWindowRgn(state.hwnd,
               CreateRoundRectRgn(0, 0, width + 1, height + 1, Scale(12, dpi) * 2,
                                  Scale(12, dpi) * 2),
               TRUE);

  ShowWindow(state.hwnd, SW_SHOW);
  SetForegroundWindow(state.hwnd);
  if (state.name != nullptr) SetFocus(state.name);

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
  if (result != nullptr) *result = state.result;
  return state.result.accepted;
}

}  // namespace fluxmanager
