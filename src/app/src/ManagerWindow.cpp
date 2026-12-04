#include "ManagerWindow.h"

#include <commctrl.h>

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

#include "UiSupport.h"
#include "fluxmanager/Layout.h"

namespace fluxphrase::app {

namespace {

constexpr wchar_t kWindowClass[] = L"FluxPhraseManagerWindow";
// _WIN32_WINNT=0x0600 下 commctrl.h 不提供 WM_DPICHANGED 宏（0x02E0），手写常量。
constexpr UINT kDpiChangedMessage = 0x02E0;

// 控件 ID 与命令 ID 见计划 §9.3。
constexpr int kIdSearch = 2001;
constexpr int kIdTree = 2002;
constexpr int kIdList = 2003;
constexpr int kIdEmpty = 2004;
constexpr int kIdStatus = 2005;

constexpr int kCmdExit = 1003;
constexpr int kCmdPhraseUp = 1104;
constexpr int kCmdPhraseDown = 1105;

// 分类递归深度上限：损坏数据可能形成环，避免栈溢出。
constexpr int kMaxCategoryDepth = 32;

// 按 sort 再 id 排序，把 parent_id 下的一层分类插到 parent 之后并继续下钻。
void AddCategories(HWND tree, HTREEITEM parent, const phrasecore::Library& lib, int64_t parent_id,
                   int depth) {
  if (depth >= kMaxCategoryDepth) return;
  std::vector<const phrasecore::Category*> level;
  level.reserve(lib.categories.size());
  for (const phrasecore::Category& c : lib.categories) {
    if (c.parent_id == parent_id) level.push_back(&c);
  }
  std::sort(level.begin(), level.end(),
            [](const phrasecore::Category* a, const phrasecore::Category* b) {
              if (a->sort != b->sort) return a->sort < b->sort;
              return a->id < b->id;
            });
  for (const phrasecore::Category* c : level) {
    TVINSERTSTRUCTW ins{};
    ins.hParent = parent;
    ins.hInsertAfter = TVI_LAST;
    ins.item.mask = TVIF_TEXT | TVIF_PARAM;
    ins.item.pszText = const_cast<LPWSTR>(c->name.c_str());
    ins.item.lParam = static_cast<LPARAM>(c->id);
    const HTREEITEM node = TreeView_InsertItem(tree, &ins);
    if (node != nullptr) AddCategories(tree, node, lib, c->id, depth + 1);
  }
}

// 在 start 及其后续兄弟（含各自子树）里找 lParam == want 的节点。
HTREEITEM FindNodeByParam(HWND tree, HTREEITEM start, int64_t want) {
  for (HTREEITEM it = start; it != nullptr; it = TreeView_GetNextSibling(tree, it)) {
    TVITEMW item{};
    item.mask = TVIF_PARAM;
    item.hItem = it;
    if (TreeView_GetItem(tree, &item) && static_cast<int64_t>(item.lParam) == want) return it;
    const HTREEITEM child = FindNodeByParam(tree, TreeView_GetChild(tree, it), want);
    if (child != nullptr) return child;
  }
  return nullptr;
}

}  // namespace

ManagerWindow::~ManagerWindow() {
  if (font_ != nullptr) {
    DeleteObject(font_);
    font_ = nullptr;
  }
  if (hwnd_ != nullptr) {
    DestroyWindow(hwnd_);
    hwnd_ = nullptr;
  }
}

int ManagerWindow::SystemDpi() const {
  HDC dc = GetDC(nullptr);
  if (dc == nullptr) return 96;
  const int dpi = GetDeviceCaps(dc, LOGPIXELSY);
  ReleaseDC(nullptr, dc);
  return dpi > 0 ? dpi : 96;
}

bool ManagerWindow::Show(HINSTANCE instance, std::wstring* error) {
  if (hwnd_ != nullptr) {
    ShowWindow(hwnd_, SW_SHOW);
    SetForegroundWindow(hwnd_);
    return true;
  }
  if (instance == nullptr) {
    if (error != nullptr) *error = L"实例句柄为空";
    return false;
  }

  INITCOMMONCONTROLSEX icc{};
  icc.dwSize = static_cast<DWORD>(sizeof(icc));
  icc.dwICC = ICC_TREEVIEW_CLASSES | ICC_LISTVIEW_CLASSES | ICC_BAR_CLASSES | ICC_STANDARD_CLASSES;
  InitCommonControlsEx(&icc);

  dpi_ = SystemDpi();

  WNDCLASSEXW wc{};
  wc.cbSize = static_cast<UINT>(sizeof(wc));
  wc.style = CS_HREDRAW | CS_VREDRAW;
  wc.lpfnWndProc = &ManagerWindow::WndProc;
  wc.hInstance = instance;
  wc.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
  wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  wc.hbrBackground = reinterpret_cast<HBRUSH>(static_cast<INT_PTR>(COLOR_WINDOW + 1));
  wc.lpszClassName = kWindowClass;
  if (RegisterClassExW(&wc) == 0 && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
    if (error != nullptr) *error = L"管理器窗口类注册失败";
    return false;
  }

  const int w = 900 * dpi_ / 96;
  const int h = 600 * dpi_ / 96;
  hwnd_ = CreateWindowExW(0, kWindowClass, L"FluxPhrase 短语管理器", WS_OVERLAPPEDWINDOW,
                          CW_USEDEFAULT, CW_USEDEFAULT, w, h, nullptr, nullptr, instance, this);
  if (hwnd_ == nullptr) {
    if (error != nullptr) *error = L"管理器窗口创建失败";
    return false;
  }
  ShowWindow(hwnd_, SW_SHOW);
  UpdateWindow(hwnd_);
  SetForegroundWindow(hwnd_);
  return true;
}

LRESULT CALLBACK ManagerWindow::WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
  ManagerWindow* self = nullptr;
  if (msg == WM_NCCREATE) {
    const auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
    self = static_cast<ManagerWindow*>(cs->lpCreateParams);
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    if (self != nullptr) self->hwnd_ = hwnd;
  } else {
    self = reinterpret_cast<ManagerWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
  }
  if (self != nullptr) return self->HandleMessage(hwnd, msg, wp, lp);
  return DefWindowProcW(hwnd, msg, wp, lp);
}

LRESULT ManagerWindow::HandleMessage(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
  switch (msg) {
    case WM_CREATE:
      dpi_ = SystemDpi();
      BuildMenu(hwnd);
      CreateChildren(hwnd);
      font_ = CreateUiFont(dpi_);
      ApplyFont(font_);
      RefreshTree();
      RefreshList();
      RefreshEmptyState();
      RefreshStatus();
      Layout();
      return 0;

    case WM_SIZE:
      Layout();
      return 0;

    case kDpiChangedMessage: {
      const int new_dpi = static_cast<int>(HIWORD(wp));
      if (new_dpi > 0) dpi_ = new_dpi;
      HFONT old = font_;
      font_ = CreateUiFont(dpi_);
      ApplyFont(font_);
      if (old != nullptr) DeleteObject(old);
      const RECT* suggested = reinterpret_cast<const RECT*>(lp);
      if (suggested != nullptr) {
        SetWindowPos(hwnd, nullptr, suggested->left, suggested->top,
                     suggested->right - suggested->left, suggested->bottom - suggested->top,
                     SWP_NOZORDER | SWP_NOACTIVATE);
      }
      Layout();
      return 0;
    }

    case WM_GETMINMAXINFO: {
      auto* mmi = reinterpret_cast<MINMAXINFO*>(lp);
      if (mmi != nullptr) {
        mmi->ptMinTrackSize.x = 360 * dpi_ / 96;
        mmi->ptMinTrackSize.y = 240 * dpi_ / 96;
      }
      return 0;
    }

    case WM_CTLCOLORSTATIC: {
      // 空态标签：透明背景 + 次要文字色，落在窗口底色上。
      HDC dc = reinterpret_cast<HDC>(wp);
      SetBkMode(dc, TRANSPARENT);
      SetTextColor(dc, GetSysColor(COLOR_GRAYTEXT));
      return reinterpret_cast<LRESULT>(GetSysColorBrush(COLOR_WINDOW));
    }

    case WM_COMMAND: {
      const int id = LOWORD(wp);
      const int code = HIWORD(wp);
      if (id == kIdSearch && code == EN_CHANGE) {
        OnSearchChanged();
        return 0;
      }
      if (code != 0) break;  // 其它控件通知交默认处理
      if (id == kCmdExit) {
        PostQuitMessage(0);  // 托盘宿主的消息循环收到 WM_QUIT 后正常退出
        return 0;
      }
      // 1001/1002/1101-1301：Task 5 接线（对话框与导入导出），Task 4 只占位。
      return 0;
    }

    case WM_NOTIFY: {
      auto* hdr = reinterpret_cast<NMHDR*>(lp);
      if (hdr != nullptr && hdr->hwndFrom == tree_ && hdr->code == TVN_SELCHANGEDW) {
        if (!syncing_tree_) OnTreeSelection(reinterpret_cast<NMTREEVIEWW*>(lp));
      }
      return 0;
    }

    case WM_CLOSE:
      ShowWindow(hwnd, SW_HIDE);  // 常驻托盘：关闭只隐藏
      return 0;

    case WM_DESTROY:
      if (hwnd_ == hwnd) hwnd_ = nullptr;
      return 0;

    default:
      break;
  }
  return DefWindowProcW(hwnd, msg, wp, lp);
}

void ManagerWindow::BuildMenu(HWND hwnd) {
  HMENU bar = CreateMenu();
  if (bar == nullptr) return;

  HMENU file = CreatePopupMenu();
  AppendMenuW(file, MF_STRING, 1001, L"导入(&I)…\tCtrl+I");
  AppendMenuW(file, MF_STRING, 1002, L"导出(&E)…\tCtrl+E");
  AppendMenuW(file, MF_SEPARATOR, 0, nullptr);
  AppendMenuW(file, MF_STRING, kCmdExit, L"退出(&X)");
  AppendMenuW(bar, MF_POPUP, reinterpret_cast<UINT_PTR>(file), L"文件(&F)");

  HMENU phrase = CreatePopupMenu();
  AppendMenuW(phrase, MF_STRING, 1101, L"新建短语(&N)…");
  AppendMenuW(phrase, MF_STRING, 1102, L"编辑短语(&E)…");
  AppendMenuW(phrase, MF_STRING, 1103, L"删除短语(&D)");
  AppendMenuW(phrase, MF_SEPARATOR, 0, nullptr);
  AppendMenuW(phrase, MF_STRING, kCmdPhraseUp, L"上移(&U)");
  AppendMenuW(phrase, MF_STRING, kCmdPhraseDown, L"下移(&W)");
  AppendMenuW(bar, MF_POPUP, reinterpret_cast<UINT_PTR>(phrase), L"短语(&P)");

  HMENU category = CreatePopupMenu();
  AppendMenuW(category, MF_STRING, 1201, L"新建分类(&N)…");
  AppendMenuW(category, MF_STRING, 1202, L"重命名分类(&R)…");
  AppendMenuW(category, MF_STRING, 1203, L"删除分类(&D)");
  AppendMenuW(bar, MF_POPUP, reinterpret_cast<UINT_PTR>(category), L"分类(&C)");

  HMENU help = CreatePopupMenu();
  AppendMenuW(help, MF_STRING, 1301, L"关于 FluxPhrase(&A)");
  AppendMenuW(bar, MF_POPUP, reinterpret_cast<UINT_PTR>(help), L"帮助(&H)");

  SetMenu(hwnd, bar);
}

void ManagerWindow::CreateChildren(HWND hwnd) {
  const auto inst =
      reinterpret_cast<HINSTANCE>(GetWindowLongPtrW(hwnd, GWLP_HINSTANCE));
  const auto id = [](int value) {
    return reinterpret_cast<HMENU>(static_cast<INT_PTR>(value));
  };

  search_ = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                            WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, 0, 0, 0, 0, hwnd,
                            id(kIdSearch), inst, nullptr);
  if (search_ != nullptr) {
    SendMessageW(search_, EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(L"搜索短语…"));
  }

  tree_ = CreateWindowExW(WS_EX_CLIENTEDGE, WC_TREEVIEWW, L"",
                          WS_CHILD | WS_VISIBLE | WS_TABSTOP | TVS_HASBUTTONS | TVS_HASLINES |
                              TVS_LINESATROOT | TVS_SHOWSELALWAYS,
                          0, 0, 0, 0, hwnd, id(kIdTree), inst, nullptr);

  list_ = CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"",
                          WS_CHILD | WS_VISIBLE | WS_TABSTOP | LVS_REPORT | LVS_SHOWSELALWAYS, 0, 0,
                          0, 0, hwnd, id(kIdList), inst, nullptr);
  if (list_ != nullptr) {
    ListView_SetExtendedListViewStyle(list_, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);
    LVCOLUMNW col{};
    col.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_SUBITEM;
    col.pszText = const_cast<LPWSTR>(L"短语");
    col.cx = 420 * dpi_ / 96;
    col.iSubItem = 0;
    ListView_InsertColumn(list_, 0, &col);
    col.pszText = const_cast<LPWSTR>(L"编码");
    col.cx = 160 * dpi_ / 96;
    col.iSubItem = 1;
    ListView_InsertColumn(list_, 1, &col);
  }

  empty_ = CreateWindowExW(0, L"STATIC", L"",
                           WS_CHILD | SS_CENTER | SS_CENTERIMAGE | SS_NOPREFIX, 0, 0, 0, 0, hwnd,
                           id(kIdEmpty), inst, nullptr);
  if (empty_ != nullptr) {
    SetWindowTextW(empty_,
                   L"暂无短语：用「短语 → 新建短语」添加，或用「文件 → 导入」导入 Fluxing 数据。");
  }

  status_ = CreateWindowExW(0, STATUSCLASSNAMEW, L"", WS_CHILD | WS_VISIBLE, 0, 0, 0, 0, hwnd,
                            id(kIdStatus), inst, nullptr);
  if (status_ != nullptr) {
    int parts[1] = {-1};
    SendMessageW(status_, SB_SETPARTS, 1, reinterpret_cast<LPARAM>(parts));
  }
}

void ManagerWindow::ApplyFont(HFONT font) {
  if (font == nullptr) return;
  HWND kids[] = {search_, tree_, list_, empty_, status_};
  for (HWND kid : kids) {
    if (kid != nullptr) SendMessageW(kid, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
  }
}

void ManagerWindow::Layout() {
  if (hwnd_ == nullptr) return;
  RECT rc{};
  if (!GetClientRect(hwnd_, &rc)) return;
  const fluxmanager::UiMetrics metrics = fluxmanager::MetricsForDpi(dpi_);
  const fluxmanager::ManagerLayout layout =
      fluxmanager::ComputeLayout(rc.right - rc.left, rc.bottom - rc.top, metrics);
  const auto place = [](HWND kid, const fluxmanager::UiRect& r) {
    if (kid == nullptr) return;
    MoveWindow(kid, r.left, r.top, r.width(), r.height(), TRUE);
  };
  place(search_, layout.search);
  place(tree_, layout.tree);
  place(list_, layout.list);
  place(empty_, layout.empty_label);
  place(status_, layout.status);
}

void ManagerWindow::RefreshTree() {
  if (tree_ == nullptr || session_ == nullptr) return;

  // 记住当前选中项的分类 id，重填后还原（找不到则回到根）。
  int64_t want = -1;
  const HTREEITEM selected = TreeView_GetSelection(tree_);
  if (selected != nullptr) {
    TVITEMW item{};
    item.mask = TVIF_PARAM;
    item.hItem = selected;
    if (TreeView_GetItem(tree_, &item)) want = static_cast<int64_t>(item.lParam);
  }

  syncing_tree_ = true;
  TreeView_DeleteAllItems(tree_);

  TVINSERTSTRUCTW root{};
  root.hParent = TVI_ROOT;
  root.hInsertAfter = TVI_LAST;
  root.item.mask = TVIF_TEXT | TVIF_PARAM;
  root.item.pszText = const_cast<LPWSTR>(L"全部短语");
  root.item.lParam = static_cast<LPARAM>(-1);
  const HTREEITEM root_item = TreeView_InsertItem(tree_, &root);

  if (root_item != nullptr) {
    TVINSERTSTRUCTW def{};
    def.hParent = root_item;
    def.hInsertAfter = TVI_LAST;
    def.item.mask = TVIF_TEXT | TVIF_PARAM;
    def.item.pszText = const_cast<LPWSTR>(L"默认分类");
    def.item.lParam = 0;
    TreeView_InsertItem(tree_, &def);
    // 顶级分类（parent_id = 0）挂在根下，子分类由递归下钻。
    AddCategories(tree_, root_item, session_->library(), 0, 0);
    TreeView_Expand(tree_, root_item, TVE_EXPAND);
  }

  HTREEITEM target = FindNodeByParam(tree_, TreeView_GetRoot(tree_), want);
  if (target == nullptr) target = TreeView_GetRoot(tree_);
  if (target != nullptr) TreeView_SelectItem(tree_, target);
  syncing_tree_ = false;
}

void ManagerWindow::RefreshList() {
  if (list_ == nullptr || session_ == nullptr) return;
  SendMessageW(list_, WM_SETREDRAW, FALSE, 0);
  ListView_DeleteAllItems(list_);
  int row = 0;
  for (const phrasecore::Phrase* p : session_->visible()) {
    if (p == nullptr) continue;
    LVITEMW item{};
    item.mask = LVIF_TEXT | LVIF_PARAM;
    item.iItem = row;
    item.pszText = const_cast<LPWSTR>(p->content.c_str());
    item.lParam = static_cast<LPARAM>(p->id);
    const int inserted = ListView_InsertItem(list_, &item);
    if (inserted >= 0 && !p->code.empty()) {
      ListView_SetItemText(list_, inserted, 1, const_cast<LPWSTR>(p->code.c_str()));
    }
    ++row;
  }
  SendMessageW(list_, WM_SETREDRAW, TRUE, 0);
  InvalidateRect(list_, nullptr, TRUE);
}

void ManagerWindow::RefreshStatus() {
  if (status_ == nullptr || session_ == nullptr) return;
  std::wstring text = L"共 " + std::to_wstring(session_->visible().size()) + L" 条 / 分类 " +
                      std::to_wstring(session_->library().categories.size()) + L" 个";
  if (!session_->last_error().empty()) text += L"；最近错误：" + session_->last_error();
  SetStatusText(status_, text);
}

void ManagerWindow::RefreshEmptyState() {
  if (empty_ == nullptr || list_ == nullptr) return;
  const bool empty = session_ == nullptr || session_->visible().empty();
  ShowWindow(list_, empty ? SW_HIDE : SW_SHOW);
  ShowWindow(empty_, empty ? SW_SHOW : SW_HIDE);
}

void ManagerWindow::OnSearchChanged() {
  std::wstring query;
  if (search_ != nullptr) {
    const int len = GetWindowTextLengthW(search_);
    if (len > 0) {
      std::vector<wchar_t> buf(static_cast<size_t>(len) + 1, L'\0');
      GetWindowTextW(search_, buf.data(), len + 1);
      query.assign(buf.data(), static_cast<size_t>(len));
    }
  }
  if (session_ != nullptr) session_->SetSearch(query);

  // 搜索态下排序无意义：禁用 1104/1105（计划 §10 Task 4 第 5 条）。
  if (hwnd_ != nullptr) {
    HMENU menu = GetMenu(hwnd_);
    if (menu != nullptr) {
      const UINT flag = query.empty() ? MF_ENABLED : MF_GRAYED;
      EnableMenuItem(menu, kCmdPhraseUp, MF_BYCOMMAND | flag);
      EnableMenuItem(menu, kCmdPhraseDown, MF_BYCOMMAND | flag);
      DrawMenuBar(hwnd_);
    }
  }

  RefreshList();
  RefreshEmptyState();
  RefreshStatus();
}

void ManagerWindow::OnTreeSelection(NMTREEVIEWW* tv) {
  if (session_ == nullptr || tv == nullptr) return;
  session_->SetSelectedCategory(static_cast<int64_t>(tv->itemNew.lParam));
  RefreshList();
  RefreshEmptyState();
  RefreshStatus();
}

}  // namespace fluxphrase::app
