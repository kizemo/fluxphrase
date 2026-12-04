#include "PhraseDialog.h"

#include <commctrl.h>

#include <algorithm>
#include <string>
#include <vector>

#include "UiSupport.h"
#include "fluxmanager/DialogLogic.h"

namespace fluxmanager {

namespace {

constexpr wchar_t kPhraseDialogClass[] = L"FluxPhrasePhraseDialog";

constexpr int kIdContent = 3001;
constexpr int kIdCode = 3002;
constexpr int kIdCategory = 3003;
constexpr int kIdError = 3004;

// 损坏数据可能形成环，限制递归深度。
constexpr int kMaxCategoryDepth = 32;

struct PhraseDialogState {
  HWND hwnd = nullptr;
  HWND owner = nullptr;
  HWND content_label = nullptr;
  HWND content = nullptr;
  HWND code_label = nullptr;
  HWND code = nullptr;
  HWND category_label = nullptr;
  HWND category = nullptr;
  HWND error = nullptr;
  HWND ok = nullptr;
  HWND cancel = nullptr;
  HFONT font = nullptr;
  int dpi = 96;
  bool editing = false;
  bool done = false;
  const phrasecore::Library* library = nullptr;
  std::wstring seed_content;
  std::wstring seed_code;
  int64_t seed_category_id = 0;
  std::vector<int64_t> category_ids;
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

void FillCategoryCombo(PhraseDialogState* state) {
  if (state->category == nullptr || state->library == nullptr) return;
  SendMessageW(state->category, CB_RESETCONTENT, 0, 0);
  state->category_ids.clear();
  SendMessageW(state->category, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"默认分类"));
  state->category_ids.push_back(0);
  AddCategoryLevel(state->category, *state->library, 0, 0, &state->category_ids);

  size_t selected = 0;
  for (size_t i = 0; i < state->category_ids.size(); ++i) {
    if (state->category_ids[i] == state->seed_category_id) {
      selected = i;
      break;
    }
  }
  SendMessageW(state->category, CB_SETCURSEL, static_cast<WPARAM>(selected), 0);
}

int64_t SelectedCategoryId(const PhraseDialogState* state) {
  if (state->category == nullptr) return 0;
  const LRESULT selected = SendMessageW(state->category, CB_GETCURSEL, 0, 0);
  if (selected == CB_ERR) return 0;
  const size_t index = static_cast<size_t>(selected);
  if (index >= state->category_ids.size()) return 0;
  return state->category_ids[index];
}

void Layout(PhraseDialogState* state) {
  if (state->hwnd == nullptr) return;
  RECT rc{};
  if (!GetClientRect(state->hwnd, &rc)) return;
  const int width = rc.right;
  const int height = rc.bottom;
  const int margin = Scale(12, state->dpi);
  const int label_height = Scale(16, state->dpi);
  const int row_height = Scale(24, state->dpi);
  const int gap = Scale(8, state->dpi);
  const int button_width = Scale(80, state->dpi);
  const int button_height = Scale(26, state->dpi);
  const int error_height = Scale(20, state->dpi);

  const int button_y = height - margin - button_height;
  const int error_y = button_y - gap - error_height;
  const int row_y = error_y - gap - row_height;
  const int content_y = margin + label_height + Scale(2, state->dpi);
  int content_height = row_y - gap - content_y;
  if (content_height < row_height) content_height = row_height;

  if (state->content_label != nullptr) {
    MoveWindow(state->content_label, margin, margin, width - 2 * margin, label_height, TRUE);
  }
  if (state->content != nullptr) {
    MoveWindow(state->content, margin, content_y, width - 2 * margin, content_height, TRUE);
  }

  const int code_label_width = Scale(36, state->dpi);
  if (state->code_label != nullptr) {
    MoveWindow(state->code_label, margin, row_y + Scale(4, state->dpi), code_label_width,
               label_height, TRUE);
  }
  const int code_x = margin + code_label_width + Scale(6, state->dpi);
  const int code_width = Scale(150, state->dpi);
  if (state->code != nullptr) {
    MoveWindow(state->code, code_x, row_y, code_width, row_height, TRUE);
  }

  const int category_label_x = code_x + code_width + Scale(16, state->dpi);
  if (state->category_label != nullptr) {
    MoveWindow(state->category_label, category_label_x, row_y + Scale(4, state->dpi),
               code_label_width, label_height, TRUE);
  }
  const int category_x = category_label_x + code_label_width + Scale(6, state->dpi);
  if (state->category != nullptr) {
    const int category_width = width - margin - category_x;
    MoveWindow(state->category, category_x, row_y, category_width, Scale(200, state->dpi), TRUE);
  }

  if (state->error != nullptr) {
    MoveWindow(state->error, margin, error_y, width - 2 * margin, error_height, TRUE);
  }

  const int cancel_x = width - margin - button_width;
  const int ok_x = cancel_x - gap - button_width;
  if (state->ok != nullptr) {
    MoveWindow(state->ok, ok_x, button_y, button_width, button_height, TRUE);
  }
  if (state->cancel != nullptr) {
    MoveWindow(state->cancel, cancel_x, button_y, button_width, button_height, TRUE);
  }
}

void ShowError(PhraseDialogState* state, const std::wstring& message) {
  if (state->error == nullptr) return;
  SetWindowTextW(state->error, message.c_str());
  ShowWindow(state->error, message.empty() ? SW_HIDE : SW_SHOW);
}

void TryAccept(PhraseDialogState* state) {
  const std::wstring content = GetControlText(state->content);
  const std::wstring code = GetControlText(state->code);
  std::wstring message;
  if (ValidatePhraseText(content, &message) != FieldError::None) {
    ShowError(state, message);
    if (state->content != nullptr) SetFocus(state->content);
    return;
  }
  if (ValidateCode(code, &message) != FieldError::None) {
    ShowError(state, message);
    if (state->code != nullptr) SetFocus(state->code);
    return;
  }
  // 约定：content 保留 Trim 前的原始输入（仅校验用 Trim 判空）；code 写 Trim 后的值。
  state->result.content = content;
  state->result.code = Trim(code);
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

  state->content_label = CreateWindowExW(0, L"STATIC", L"内容", base | SS_LEFT, 0, 0, 0, 0,
                                         state->hwnd, nullptr, instance, nullptr);
  state->content = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                                   base | WS_TABSTOP | ES_LEFT | ES_MULTILINE | ES_AUTOVSCROLL |
                                       ES_WANTRETURN | WS_VSCROLL,
                                   0, 0, 0, 0, state->hwnd, id(kIdContent), instance, nullptr);
  state->code_label = CreateWindowExW(0, L"STATIC", L"编码", base | SS_LEFT, 0, 0, 0, 0,
                                      state->hwnd, nullptr, instance, nullptr);
  state->code = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                                base | WS_TABSTOP | ES_LEFT | ES_AUTOHSCROLL, 0, 0, 0, 0,
                                state->hwnd, id(kIdCode), instance, nullptr);
  state->category_label = CreateWindowExW(0, L"STATIC", L"分类", base | SS_LEFT, 0, 0, 0, 0,
                                          state->hwnd, nullptr, instance, nullptr);
  state->category = CreateWindowExW(
      0, WC_COMBOBOXW, L"", base | WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST | CBS_HASSTRINGS,
      0, 0, 0, 0, state->hwnd, id(kIdCategory), instance, nullptr);
  state->error = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | SS_LEFT | SS_NOPREFIX, 0, 0, 0, 0,
                                 state->hwnd, id(kIdError), instance, nullptr);
  state->ok = CreateWindowExW(0, L"BUTTON", L"确定",
                              base | WS_TABSTOP | BS_DEFPUSHBUTTON, 0, 0, 0, 0, state->hwnd,
                              id(IDOK), instance, nullptr);
  state->cancel = CreateWindowExW(0, L"BUTTON", L"取消", base | WS_TABSTOP | BS_PUSHBUTTON, 0, 0,
                                  0, 0, state->hwnd, id(IDCANCEL), instance, nullptr);

  if (state->content != nullptr) {
    SetWindowSubclass(state->content, ContentSubclassProc, 1, 0);
  }
  SetWindowTextW(state->content, state->seed_content.c_str());
  SetWindowTextW(state->code, state->seed_code.c_str());
  FillCategoryCombo(state);
}

void ApplyFont(PhraseDialogState* state) {
  if (state->font == nullptr) return;
  HWND children[] = {state->content_label, state->content, state->code_label,
                     state->code,          state->category_label, state->category,
                     state->error,         state->ok,             state->cancel};
  for (HWND child : children) {
    if (child != nullptr) {
      SendMessageW(child, WM_SETFONT, reinterpret_cast<WPARAM>(state->font), TRUE);
    }
  }
}

LRESULT HandleMessage(PhraseDialogState* state, HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
  switch (msg) {
    case WM_CREATE:
      state->hwnd = hwnd;
      state->font = fluxphrase::app::CreateUiFont(state->dpi);
      CreateChildren(state);
      ApplyFont(state);
      Layout(state);
      if (state->content != nullptr) SetFocus(state->content);
      return 0;

    case WM_SIZE:
      Layout(state);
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

    case WM_KEYDOWN:
      if (wp == VK_ESCAPE) {
        state->done = true;
        return 0;
      }
      break;

    case WM_CLOSE:
      state->done = true;  // 视同取消；窗口由模态循环收尾销毁
      return 0;

    case WM_CTLCOLORSTATIC: {
      HDC dc = reinterpret_cast<HDC>(wp);
      SetBkMode(dc, TRANSPARENT);
      const bool is_error = reinterpret_cast<HWND>(lp) == state->error;
      SetTextColor(dc, is_error ? RGB(192, 0, 0) : GetSysColor(COLOR_WINDOWTEXT));
      return reinterpret_cast<LRESULT>(GetSysColorBrush(COLOR_WINDOW));
    }

    case WM_DESTROY:
      if (state->font != nullptr) {
        DeleteObject(state->font);
        state->font = nullptr;
      }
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
  wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  wc.hbrBackground = reinterpret_cast<HBRUSH>(static_cast<INT_PTR>(COLOR_WINDOW + 1));
  wc.lpszClassName = kPhraseDialogClass;
  RegisterClassExW(&wc);  // 已注册（ERROR_CLASS_ALREADY_EXISTS）时忽略
}

}  // namespace

bool ShowPhraseDialog(HWND owner, int dpi, bool editing, const phrasecore::Library& library,
                      const PhraseDialogSeed& seed, PhraseDialogResult* result) {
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
  state.result.content = seed.content;
  state.result.code = seed.code;
  state.result.category_id = seed.category_id;

  const DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU;
  const DWORD exstyle = WS_EX_DLGMODALFRAME;
  RECT rc{0, 0, Scale(560, dpi), Scale(360, dpi)};
  AdjustWindowRectEx(&rc, style, FALSE, exstyle);
  RECT owner_rect{};
  if (!GetWindowRect(owner, &owner_rect)) owner_rect = RECT{0, 0, 0, 0};
  const int width = rc.right - rc.left;
  const int height = rc.bottom - rc.top;
  const int x = owner_rect.left + ((owner_rect.right - owner_rect.left) - width) / 2;
  const int y = owner_rect.top + ((owner_rect.bottom - owner_rect.top) - height) / 2;

  EnableWindow(owner, FALSE);
  state.hwnd = CreateWindowExW(exstyle, kPhraseDialogClass,
                               editing ? L"编辑短语" : L"新建短语", style, x, y, width, height,
                               owner, nullptr, instance, &state);
  if (state.hwnd == nullptr) {
    EnableWindow(owner, TRUE);
    return false;
  }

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
