#include "CategoryDialog.h"

#include <commctrl.h>

#include <algorithm>
#include <string>
#include <vector>

#include "UiSupport.h"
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
  HFONT font = nullptr;
  int dpi = 96;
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
  SendMessageW(state->parent, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"（顶级）"));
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

  const int first_y = margin;
  const int first_row_y = first_y + label_height + Scale(2, state->dpi);
  const int second_y = first_row_y + row_height + gap;
  const int second_row_y = second_y + label_height + Scale(2, state->dpi);

  if (state->name_label != nullptr) {
    MoveWindow(state->name_label, margin, first_y, width - 2 * margin, label_height, TRUE);
  }
  if (state->name != nullptr) {
    MoveWindow(state->name, margin, first_row_y, width - 2 * margin, row_height, TRUE);
  }
  if (state->parent_label != nullptr) {
    MoveWindow(state->parent_label, margin, second_y, width - 2 * margin, label_height, TRUE);
  }
  if (state->parent != nullptr) {
    MoveWindow(state->parent, margin, second_row_y, width - 2 * margin, Scale(200, state->dpi),
               TRUE);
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
  cfg.dwFlags = TDCBF_YES_BUTTON | TDCBF_NO_BUTTON;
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
    const std::wstring text = L"同一父级下已存在名为「" + name + L"」的分类。仍要保存吗？";
    if (!Confirm(state->hwnd, L"分类名称重复", text)) {
      ShowError(state, L"名称与同级分类重复");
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

  state->name_label = CreateWindowExW(0, L"STATIC", L"名称", base | SS_LEFT, 0, 0, 0, 0,
                                      state->hwnd, nullptr, instance, nullptr);
  state->name = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                                base | WS_TABSTOP | ES_LEFT | ES_AUTOHSCROLL, 0, 0, 0, 0,
                                state->hwnd, id(kIdName), instance, nullptr);
  state->parent_label = CreateWindowExW(0, L"STATIC", L"父级分类", base | SS_LEFT, 0, 0, 0, 0,
                                        state->hwnd, nullptr, instance, nullptr);
  state->parent = CreateWindowExW(
      0, WC_COMBOBOXW, L"", base | WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST | CBS_HASSTRINGS,
      0, 0, 0, 0, state->hwnd, id(kIdParent), instance, nullptr);
  state->error = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | SS_LEFT | SS_NOPREFIX, 0, 0, 0, 0,
                                 state->hwnd, id(kIdError), instance, nullptr);
  state->ok = CreateWindowExW(0, L"BUTTON", L"确定",
                              base | WS_TABSTOP | BS_DEFPUSHBUTTON, 0, 0, 0, 0, state->hwnd,
                              id(IDOK), instance, nullptr);
  state->cancel = CreateWindowExW(0, L"BUTTON", L"取消", base | WS_TABSTOP | BS_PUSHBUTTON, 0, 0,
                                  0, 0, state->hwnd, id(IDCANCEL), instance, nullptr);

  SetWindowTextW(state->name, state->seed_name.c_str());
  FillParentCombo(state);
  // 无 ReparentCategory：编辑态父级只读（D-5）。
  if (state->editing && state->parent != nullptr) EnableWindow(state->parent, FALSE);
}

void ApplyFont(CategoryDialogState* state) {
  if (state->font == nullptr) return;
  HWND children[] = {state->name_label, state->name,   state->parent_label, state->parent,
                     state->error,      state->ok,     state->cancel};
  for (HWND child : children) {
    if (child != nullptr) {
      SendMessageW(child, WM_SETFONT, reinterpret_cast<WPARAM>(state->font), TRUE);
    }
  }
}

LRESULT HandleMessage(CategoryDialogState* state, HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
  switch (msg) {
    case WM_CREATE:
      state->hwnd = hwnd;
      state->font = fluxphrase::app::CreateUiFont(state->dpi);
      CreateChildren(state);
      ApplyFont(state);
      Layout(state);
      if (state->name != nullptr) SetFocus(state->name);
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
  wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  wc.hbrBackground = reinterpret_cast<HBRUSH>(static_cast<INT_PTR>(COLOR_WINDOW + 1));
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

  const DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU;
  const DWORD exstyle = WS_EX_DLGMODALFRAME;
  RECT rc{0, 0, Scale(420, dpi), Scale(220, dpi)};
  AdjustWindowRectEx(&rc, style, FALSE, exstyle);
  RECT owner_rect{};
  if (!GetWindowRect(owner, &owner_rect)) owner_rect = RECT{0, 0, 0, 0};
  const int width = rc.right - rc.left;
  const int height = rc.bottom - rc.top;
  const int x = owner_rect.left + ((owner_rect.right - owner_rect.left) - width) / 2;
  const int y = owner_rect.top + ((owner_rect.bottom - owner_rect.top) - height) / 2;

  EnableWindow(owner, FALSE);
  state.hwnd = CreateWindowExW(exstyle, kCategoryDialogClass,
                               editing ? L"编辑分类" : L"新建分类", style, x, y, width, height,
                               owner, nullptr, instance, &state);
  if (state.hwnd == nullptr) {
    EnableWindow(owner, TRUE);
    return false;
  }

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
