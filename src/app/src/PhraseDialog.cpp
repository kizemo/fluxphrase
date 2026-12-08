#include "fluxconfig/I18n.h"
#include "PhraseDialog.h"

#include <commctrl.h>

#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

#include "UiSupport.h"
#include "UiTheme.h"
#include "CardShadow.h"
#include "fluxmanager/DialogLogic.h"

namespace fluxmanager {

namespace {

constexpr wchar_t kPhraseDialogClass[] = L"FluxPhrasePhraseDialog";

constexpr int kIdContent = 3001;
constexpr int kIdCategory = 3003;
constexpr int kIdError = 3004;

// 分类下拉末尾的哨兵项：选中它即请求新建分类（仅当回调非空时才加进下拉）。
constexpr wchar_t kNewCategoryLabel[] = L"＋ 新建分类…";

// CBN_SELCHANGE 里不能就地弹窗（下拉仍握着鼠标捕获），延后到下拉关闭后处理。
constexpr UINT kMsgCategoryPicked = WM_APP + 2;

// 损坏数据可能形成环，限制递归深度。
constexpr int kMaxCategoryDepth = 32;

struct PhraseDialogState {
  HWND hwnd = nullptr;
  HWND owner = nullptr;
  HWND content_label = nullptr;
  HWND content = nullptr;
  HWND category_label = nullptr;
  HWND category = nullptr;
  HWND error = nullptr;
  HWND ok = nullptr;
  HWND cancel = nullptr;
  HWND count = nullptr;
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
  std::wstring seed_content;
  std::wstring seed_code;
  int64_t seed_category_id = 0;
  std::vector<int64_t> category_ids;
  // 「＋ 新建分类…」回调（为空则下拉只列既有分类，如下拉框用于编辑短语时）。
  PhraseDialogCreateCategory create_category = nullptr;
  void* create_context = nullptr;
  int64_t pending_category_id = 0;  // 当前选中分类 id；选中哨兵项时不变
  PhraseDialogResult result;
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

// 按 ManagerWindow 树序追加分类：sort 再 id、深度优先、每级 2 个 U+3000。
void AddCategoryLevel(HWND combo, const phrasecore::Library& library, int64_t parent_id, int depth,
                      std::vector<int64_t>* ids) {
  if (depth >= kMaxCategoryDepth) return;
  std::vector<const phrasecore::Category*> level;
  for (const phrasecore::Category& category : library.categories) {
    if (category.parent_id == parent_id) level.push_back(&category);
  }
  std::sort(level.begin(), level.end(),
            [](const phrasecore::Category* a, const phrasecore::Category* b) {
              if (a->sort != b->sort) return a->sort < b->sort;
              return a->id < b->id;
            });
  for (const phrasecore::Category* category : level) {
    std::wstring label(static_cast<size_t>(depth) * 2, L'\u3000');
    label += category->name;
    const LRESULT index = SendMessageW(combo, CB_ADDSTRING, 0,
                                       reinterpret_cast<LPARAM>(label.c_str()));
    if (index == CB_ERR) continue;
    ids->push_back(category->id);
    AddCategoryLevel(combo, library, category->id, depth + 1, ids);
  }
}

void FillCategoryCombo(PhraseDialogState* state, int64_t preferred_id) {
  if (state->category == nullptr || state->library == nullptr) return;
  SendMessageW(state->category, CB_RESETCONTENT, 0, 0);
  state->category_ids.clear();
  SendMessageW(state->category, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(Tr(L"默认分类")));
  state->category_ids.push_back(0);
  AddCategoryLevel(state->category, *state->library, 0, 0, &state->category_ids);
  // 哨兵项必须最后加：它的下标恒等于 category_ids.size()，选择判定只看下标。
  if (state->create_category != nullptr) {
    SendMessageW(state->category, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(Tr(kNewCategoryLabel)));
  }

  size_t selected = 0;
  for (size_t i = 0; i < state->category_ids.size(); ++i) {
    if (state->category_ids[i] == preferred_id) {
      selected = i;
      break;
    }
  }
  SendMessageW(state->category, CB_SETCURSEL, static_cast<WPARAM>(selected), 0);
  state->pending_category_id = state->category_ids[selected];
}

int64_t SelectedCategoryId(const PhraseDialogState* state) {
  if (state->category == nullptr) return state->pending_category_id;
  const LRESULT selected = SendMessageW(state->category, CB_GETCURSEL, 0, 0);
  if (selected == CB_ERR) return state->pending_category_id;
  const size_t index = static_cast<size_t>(selected);
  if (index >= state->category_ids.size()) return state->pending_category_id;  // 哨兵项
  return state->category_ids[index];
}

void Layout(PhraseDialogState* state) {
  if (state->hwnd == nullptr) return;
  RECT rc{};
  if (!GetClientRect(state->hwnd, &rc)) return;
  const int width = rc.right;
  const int pad = Scale(16, state->dpi);
  const int label_h = Scale(14, state->dpi);
  const int content_h = Scale(238, state->dpi);
  const int button_w = Scale(80, state->dpi);
  const int button_h = Scale(32, state->dpi);
  const int button_gap = Scale(10, state->dpi);
  const int inner_w = width - 2 * pad;

  // 卡片几何（逻辑 px@96dpi，客户 400×486）：页眉 46 / 分类标签 60 组合 78 /
  // 内容标签 122 框 140..378（去掉编码字段后加高）/ 计数 382 / 错误 404 / 脚线 430。
  if (state->category_label != nullptr) {
    MoveWindow(state->category_label, pad, Scale(60, state->dpi), inner_w, label_h, TRUE);
  }
  if (state->category != nullptr) {
    SendMessageW(state->category, CB_SETITEMHEIGHT, static_cast<WPARAM>(-1),
                 Scale(30, state->dpi));
    MoveWindow(state->category, pad, Scale(78, state->dpi), inner_w, Scale(200, state->dpi),
               TRUE);
  }
  if (state->content_label != nullptr) {
    MoveWindow(state->content_label, pad, Scale(122, state->dpi), inner_w, label_h, TRUE);
  }
  if (state->content != nullptr) {
    MoveWindow(state->content, pad, Scale(140, state->dpi), inner_w, content_h, TRUE);
  }
  if (state->count != nullptr) {
    MoveWindow(state->count, pad, Scale(382, state->dpi), inner_w, Scale(16, state->dpi), TRUE);
  }
  if (state->error != nullptr) {
    MoveWindow(state->error, pad, Scale(404, state->dpi), inner_w, Scale(18, state->dpi), TRUE);
  }
  state->footer_top = Scale(430, state->dpi);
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

void ShowError(PhraseDialogState* state, const std::wstring& message) {
  if (state->error == nullptr) return;
  SetWindowTextW(state->error, message.c_str());
  ShowWindow(state->error, message.empty() ? SW_HIDE : SW_SHOW);
}

void TryAccept(PhraseDialogState* state) {
  const std::wstring content = GetControlText(state->content);
  std::wstring message;
  if (ValidatePhraseText(content, &message) != FieldError::None) {
    ShowError(state, message);
    if (state->content != nullptr) SetFocus(state->content);
    return;
  }
  // 约定：content 保留 Trim 前的原始输入（仅校验用 Trim 判空）。编码字段已从对话框移除：
  // 编辑时沿用 seed（原短语）编码，新建时为空串。
  state->result.content = content;
  state->result.code = state->seed_code;
  state->result.category_id = SelectedCategoryId(state);
  state->result.accepted = true;
  state->done = true;
}

// 多行内容框里的 Enter 必须落成换行，其余键（含 Tab）交默认处理。
LRESULT CALLBACK ContentSubclassProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id,
                                     DWORD_PTR) {
  if (msg == WM_GETDLGCODE) {
    const LRESULT code = DefSubclassProc(hwnd, msg, wp, lp);
    if (wp == VK_RETURN) return code | DLGC_WANTALLKEYS;
    return code;
  }
  if (msg == WM_NCDESTROY) {
    const LRESULT result = DefSubclassProc(hwnd, msg, wp, lp);
    RemoveWindowSubclass(hwnd, ContentSubclassProc, id);
    return result;
  }
  return DefSubclassProc(hwnd, msg, wp, lp);
}

void CreateChildren(PhraseDialogState* state) {
  if (state->hwnd == nullptr) return;
  const HINSTANCE instance =
      reinterpret_cast<HINSTANCE>(GetWindowLongPtrW(state->hwnd, GWLP_HINSTANCE));
  const auto id = [](int value) {
    return reinterpret_cast<HMENU>(static_cast<INT_PTR>(value));
  };
  const DWORD base = WS_CHILD | WS_VISIBLE;

  state->category = CreateWindowExW(
      0, WC_COMBOBOXW, L"", base | WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST | CBS_HASSTRINGS | CBS_OWNERDRAWFIXED,
      0, 0, 0, 0, state->hwnd, id(kIdCategory), instance, nullptr);
  state->content_label = CreateWindowExW(0, L"STATIC", Tr(L"内容"), base | SS_LEFT | SS_NOPREFIX,
                                         0, 0, 0, 0, state->hwnd, nullptr, instance, nullptr);
  state->content = CreateWindowExW(0, L"EDIT", L"",
                                   base | WS_TABSTOP | ES_LEFT | ES_MULTILINE | ES_AUTOVSCROLL |
                                       ES_WANTRETURN | WS_VSCROLL,
                                   0, 0, 0, 0, state->hwnd, id(kIdContent), instance, nullptr);
  state->count = CreateWindowExW(0, L"STATIC", L"", base | SS_RIGHT | SS_NOPREFIX, 0, 0, 0, 0,
                                 state->hwnd, nullptr, instance, nullptr);
  state->category_label = CreateWindowExW(0, L"STATIC", Tr(L"分类"), base | SS_LEFT | SS_NOPREFIX,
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
  if (state->category != nullptr) {
    SetWindowPos(state->category, HWND_BOTTOM, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
  }

  if (state->content != nullptr) {
    SetWindowSubclass(state->content, ContentSubclassProc, 1, 0);
  }
  SetWindowTextW(state->content, state->seed_content.c_str());
  FillCategoryCombo(state, state->seed_category_id);
}

void ApplyFont(PhraseDialogState* state) {
  const HWND body[] = {state->content, state->category, state->error};
  for (HWND child : body) {
    if (child != nullptr && state->font != nullptr) {
      SendMessageW(child, WM_SETFONT, reinterpret_cast<WPARAM>(state->font), TRUE);
    }
  }
  const HWND labels[] = {state->content_label, state->category_label, state->count};
  for (HWND child : labels) {
    if (child != nullptr && state->label_font != nullptr) {
      SendMessageW(child, WM_SETFONT, reinterpret_cast<WPARAM>(state->label_font), TRUE);
    }
  }
}

// 父窗只绘白底＋页眉（标题居中＋下边线）；标签/计数/脚线均为子控件，规避组合框高矩形裁剪。
void PaintCard(PhraseDialogState* state, HWND hwnd) {
  PAINTSTRUCT ps{};
  HDC dc = BeginPaint(hwnd, &ps);
  RECT client{};
  GetClientRect(hwnd, &client);
  FillRect(dc, &client, state->bg_brush);
  RECT header{0, 0, client.right, Scale(46, state->dpi)};
  HGDIOBJ old_font = SelectObject(dc, state->title_font);
  SetBkMode(dc, TRANSPARENT);
  SetTextColor(dc, fluxui::kTextPrimary);
  DrawTextW(dc, state->editing ? Tr(L"编辑短语") : Tr(L"新建短语"), -1, &header,
            DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
  SelectObject(dc, old_font);
  fluxui::DrawLine(dc, 0, header.bottom, client.right, header.bottom, fluxui::kSelection);
  EndPaint(hwnd, &ps);
}

void DrawDialogButton(PhraseDialogState* state, const DRAWITEMSTRUCT* dis) {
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

void UpdateCount(PhraseDialogState* state) {
  if (state->count == nullptr) return;
  const std::wstring text = GetControlText(state->content);
  int n = 0;
  for (wchar_t ch : text) {
    if (ch != L'\r' && ch != L'\n') ++n;
  }
  wchar_t buf[32];
  swprintf_s(buf, Tr(L"%d 字"), n);
  SetWindowTextW(state->count, buf);
}

LRESULT HandleMessage(PhraseDialogState* state, HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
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
      UpdateCount(state);
      if (state->content != nullptr) SetFocus(state->content);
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
      if (HIWORD(wp) == EN_CHANGE && id == kIdContent) {
        UpdateCount(state);
        return 0;
      }
      // 分类下拉换选：选中哨兵项时只记请求，等下拉关闭后再叠模态分类框。
      if (id == kIdCategory && HIWORD(wp) == CBN_SELCHANGE) {
        const LRESULT selected = SendMessageW(state->category, CB_GETCURSEL, 0, 0);
        if (selected != CB_ERR && static_cast<size_t>(selected) < state->category_ids.size()) {
          state->pending_category_id = state->category_ids[static_cast<size_t>(selected)];
        } else if (state->create_category != nullptr) {
          PostMessageW(hwnd, kMsgCategoryPicked, 0, 0);
        }
        return 0;
      }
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

    // 哨兵项「＋ 新建分类…」：此处下拉已关闭，可以安全地叠一个模态分类框。
    case kMsgCategoryPicked: {
      int64_t created = 0;
      if (state->create_category != nullptr &&
          state->create_category(state->create_context, hwnd, state->pending_category_id,
                                 &created) &&
          created > 0) {
        FillCategoryCombo(state, created);
      } else {
        FillCategoryCombo(state, state->pending_category_id);  // 取消：还原原选择
      }
      return 0;
    }

    // CBS_OWNERDRAWFIXED 的组合框必须回 WM_MEASUREITEM：不回则下拉项高度为 0，
    // 展开后一项都画不出来（「只有蓝色下拉框、没有选项」的根因）。三处对话框同修。
    case WM_MEASUREITEM: {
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
  PhraseDialogState* state = nullptr;
  if (msg == WM_NCCREATE) {
    const auto* create = reinterpret_cast<const CREATESTRUCTW*>(lp);
    state = static_cast<PhraseDialogState*>(create->lpCreateParams);
    if (state != nullptr) {
      state->hwnd = hwnd;
      SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(state));
    }
  } else {
    state = reinterpret_cast<PhraseDialogState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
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
  wc.lpszClassName = kPhraseDialogClass;
  RegisterClassExW(&wc);  // 已注册（ERROR_CLASS_ALREADY_EXISTS）时忽略
}

}  // namespace

bool ShowPhraseDialog(HWND owner, int dpi, bool editing, const phrasecore::Library& library,
                      const PhraseDialogSeed& seed, PhraseDialogResult* result,
                      PhraseDialogCreateCategory create_category, void* create_context) {
  if (result != nullptr) {
    result->content = seed.content;
    result->code = seed.code;
    result->category_id = seed.category_id;
    result->accepted = false;
  }
  if (owner == nullptr || !IsWindow(owner)) return false;
  if (dpi <= 0) dpi = 96;

  const HINSTANCE instance =
      reinterpret_cast<HINSTANCE>(GetWindowLongPtrW(owner, GWLP_HINSTANCE));
  RegisterDialogClass(instance);

  PhraseDialogState state;
  state.owner = owner;
  state.dpi = dpi;
  state.editing = editing;
  state.library = &library;
  state.seed_content = seed.content;
  state.seed_code = seed.code;
  state.seed_category_id = seed.category_id;
  state.pending_category_id = seed.category_id;
  state.create_category = create_category;
  state.create_context = create_context;
  state.result.content = seed.content;
  state.result.code = seed.code;
  state.result.category_id = seed.category_id;

  const DWORD style = WS_POPUP | WS_CLIPCHILDREN;
  const DWORD exstyle = 0;
  const int width = Scale(400, dpi);
  const int height = Scale(486, dpi);
  RECT owner_rect{};
  if (!GetWindowRect(owner, &owner_rect)) owner_rect = RECT{0, 0, 0, 0};
  const int x = owner_rect.left + ((owner_rect.right - owner_rect.left) - width) / 2;
  const int y = owner_rect.top + ((owner_rect.bottom - owner_rect.top) - height) / 2;

  EnableWindow(owner, FALSE);
  state.hwnd = CreateWindowExW(exstyle, kPhraseDialogClass,
                               editing ? Tr(L"编辑短语") : Tr(L"新建短语"), style, x, y, width, height,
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
  if (state.content != nullptr) SetFocus(state.content);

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
