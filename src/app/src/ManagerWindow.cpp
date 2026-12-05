#include "ManagerWindow.h"

#include <commctrl.h>

#include <algorithm>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "CategoryDialog.h"
#include "DragSort.h"
#include "PhraseDialog.h"
#include "TextSender.h"
#include "UiSupport.h"
#include "fluxmanager/DialogLogic.h"
#include "fluxmanager/Layout.h"
#include "fluxmanager/Version.h"

namespace fluxphrase::app {

namespace {

constexpr wchar_t kWindowClass[] = L"FluxPhraseManagerWindow";
// 双击上屏的解耦消息。comctl32 在自己的鼠标帧内派发 NM_DBLCLK；在通知栈上直接切前台
// 并泵消息，剩余鼠标/重绘消息会被重入派回 ListView（排查期间观测到过 AppCrash）。
// 双击只投递本消息，等鼠标帧完整退栈后再真正上屏。
constexpr UINT kMsgDeliverRow = WM_APP + 1;
// _WIN32_WINNT=0x0600 下 commctrl.h 不提供 WM_DPICHANGED 宏（0x02E0），手写常量。
constexpr UINT kDpiChangedMessage = 0x02E0;

// 控件 ID 与命令 ID 见计划 §9.3。
constexpr int kIdSearch = 2001;
constexpr int kIdTree = 2002;
constexpr int kIdList = 2003;
constexpr int kIdEmpty = 2004;
constexpr int kIdStatus = 2005;

constexpr int kCmdExit = 1003;
constexpr int kCmdPhraseNew = 1101;
constexpr int kCmdPhraseEdit = 1102;
constexpr int kCmdPhraseDelete = 1103;
constexpr int kCmdPhraseUp = 1104;
constexpr int kCmdPhraseDown = 1105;
constexpr int kCmdCategoryNew = 1201;
constexpr int kCmdCategoryRename = 1202;
constexpr int kCmdCategoryDelete = 1203;
constexpr int kCmdAbout = 1301;

// 分类递归深度上限：损坏数据可能形成环，避免栈溢出。
constexpr int kMaxCategoryDepth = 32;

// 拖拽提示串（Task 6，D-7 / D-1 之外的视图限制）。
// 拒绝起拖的提示已收进 DragSort::DragRejectHint（fixup2 F2：文案集中才能单测断言「有反馈」）。
constexpr wchar_t kHintCrossScope[] = L"请用『编辑分类』修改上级";
// 拖到列表外 / 无落点 = 取消（计划 :908）。fixup3 O1：取消也要落一句文案，
// 否则状态栏残留上一帧提示，甩出界外释放时会被读成「已执行」。
constexpr wchar_t kHintDragCancelled[] = L"已取消拖拽排序";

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

namespace {

// 本进程的窗口不是宿主：管理器自身、对话框、托盘窗口都要排除。
bool IsOwnProcessWindow(HWND wnd) {
  if (wnd == nullptr) return false;
  DWORD pid = 0;
  GetWindowThreadProcessId(wnd, &pid);
  return pid == GetCurrentProcessId();
}

// host 是否在前台：前台可能是 host 的子窗口（输入框）或被它拥有的弹窗。
bool IsForegroundOf(HWND host) {
  if (host == nullptr) return false;
  HWND fg = GetForegroundWindow();
  if (fg == nullptr) return false;
  if (fg == host) return true;
  return GetAncestor(fg, GA_ROOT) == host;
}

// §21.19：把挂起的消息派发干净，并等「鼠标手势彻底了结」这件事成立。
// 背景：双击序列的最后一个 WM_LBUTTONUP 若还没被本线程派发（或系统输入线程还没把
// 这次点击处理完），此时向别的进程请求「把前台交回来」会被系统挂起（前台短暂变成
// NULL）⇒ 切前台那一步必然超时 ⇒ 上屏失败（实测约 1/8 概率，双击路径专属）。
// 两个条件都要满足：
//   ① 本线程队列里不再挂 WM_LBUTTONUP（= 左键松开已被本线程派发）；
//   ② 再给系统一小段缓冲（min_settle_ms），让输入线程把这次点击彻底收尾。
// GetAsyncKeyState 读的是全局物理状态、不反映本线程队列 ⇒ 队列侧只能直接探测消息。
// 注意：不能用 GetQueueStatus() & QS_LBUTTON —— 本工程 WINVER 下 QS_LBUTTON 未声明、
// GetQueueStatus 还需要显式 flags 参数（§21.19 门禁编译红就是这个原因）。
bool PendingLeftButtonUp() {
  MSG probe;
  return PeekMessageW(&probe, nullptr, WM_LBUTTONUP, WM_LBUTTONUP, PM_NOREMOVE) != FALSE;
}

bool SettleMouseGesture(int timeout_ms, int min_settle_ms) {
  const ULONGLONG deadline = GetTickCount64() + static_cast<ULONGLONG>(timeout_ms);
  const ULONGLONG start = GetTickCount64();
  for (;;) {
    MSG msg;
    while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
      if (msg.message == WM_QUIT) {
        PostQuitMessage(static_cast<int>(msg.wParam));
        return false;
      }
      TranslateMessage(&msg);
      DispatchMessageW(&msg);
    }
    const ULONGLONG now = GetTickCount64();
    const bool quiet = !PendingLeftButtonUp();
    if (quiet && (now - start) >= static_cast<ULONGLONG>(min_settle_ms)) return true;
    if (now >= deadline) return false;
    Sleep(5);
  }
}

}  // namespace

// WinEvent 回调是静态函数，需要一条回到实例的路；管理器窗口进程内唯一。
// 析构时清空，避免回调打到已销毁的对象。
static ManagerWindow* g_self = nullptr;

ManagerWindow::~ManagerWindow() {
  if (fg_hook_ != nullptr) {
    UnhookWinEvent(fg_hook_);
    fg_hook_ = nullptr;
  }
  if (list_ != nullptr && list_proc_ != nullptr) {
    SetWindowLongPtrW(list_, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(list_proc_));
    list_proc_ = nullptr;
  }
  if (tree_ != nullptr && tree_proc_ != nullptr) {
    SetWindowLongPtrW(tree_, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(tree_proc_));
    tree_proc_ = nullptr;
  }
  if (g_self == this) g_self = nullptr;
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
    // 从宿主点回管理器时前台已是自己，缓存里必须留着上一个外部窗口；
    // IsOwnProcessWindow 会挡掉自己，所以这里照记不误。
    NoteExternalForeground(GetForegroundWindow());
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
  // 建窗前记一次前台：随后的 SetForegroundWindow 会把前台换成自己。
  NoteExternalForeground(GetForegroundWindow());
  ShowWindow(hwnd_, SW_SHOW);
  UpdateWindow(hwnd_);
  SetForegroundWindow(hwnd_);
  if (g_self == nullptr) g_self = this;
  // 之后用户点进任何外部窗口，WinEvent 都会把宿主更新成最新的那个。
  if (fg_hook_ == nullptr) {
    fg_hook_ = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, nullptr,
                               &ManagerWindow::OnForegroundEvent, 0, 0,
                               WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
  }
  return true;
}

// ---- 上屏（M4 前置能力；本轮按用户要求提前落地）----

void ManagerWindow::NoteExternalForeground(HWND hwnd) {
  if (hwnd == nullptr) return;
  if (IsOwnProcessWindow(hwnd)) return;  // 自己的窗口不是宿主
  host_window_ = hwnd;
}

void CALLBACK ManagerWindow::OnForegroundEvent(HWINEVENTHOOK, DWORD event, HWND hwnd,
                                               LONG id_object, LONG id_child, DWORD, DWORD) {
  if (event != EVENT_SYSTEM_FOREGROUND) return;
  if (id_object != OBJID_WINDOW || id_child != CHILDID_SELF) return;
  if (g_self == nullptr) return;
  g_self->NoteExternalForeground(hwnd);
}

HWND ManagerWindow::ResolveHostWindow() const {
  if (host_window_ == nullptr || !IsWindow(host_window_)) return nullptr;
  if (IsOwnProcessWindow(host_window_)) return nullptr;
  return host_window_;
}

bool ManagerWindow::WaitForForeground(HWND host, int timeout_ms) {
  if (host == nullptr) return false;
  const ULONGLONG deadline = GetTickCount64() + static_cast<ULONGLONG>(timeout_ms);
  // 纯轮询，绝不泵消息。
  // 实测归因（§21.14 与 §21.15）：把 NM_DBLCLK 改成 PostMessageW 解耦后，崩溃点一字未变，
  // 仍是 COMCTL32.dll 0x1184ba / 0xc000041d。说明病灶不是「通知栈重入」本身，而是双击后的
  // 竞态窗口里任何一次 PeekMessageW + DispatchMessageW —— 它会把这一帧残留的鼠标/重绘消息
  // 当场派回 comctl32。切前台是跨线程操作，本线程不需要泵消息配合；排队消息留给主循环，
  // 等本函数退出后再正常派发，顺序和栈都回到 comctl32 期望的样子。
  for (;;) {
    if (IsForegroundOf(host)) return true;
    if (GetTickCount64() >= deadline) return false;
    Sleep(5);
  }
}

bool ManagerWindow::DeliverText(const std::wstring& text) {
  if (hwnd_ == nullptr || text.empty()) return false;
  HWND host = ResolveHostWindow();
  if (host == nullptr) {
    if (status_ != nullptr) {
      SetStatusText(status_, L"上屏失败：没有记录到宿主窗口，请先点一下要输入的输入框再打开 FluxPhrase");
    }
    return false;
  }

  // §21.19 实测（两轮红样本）：切前台这一步失败时前台窗口变成 NULL，激活请求被系统
  // 挂起 600ms 也不生效。红样本的共同特征是「双击的最后一个 WM_LBUTTONUP 还没被本线程
  // 派发」——此时本线程输入队列的 QS_LBUTTON 还置位，系统不接受「把前台交给别的进程」。
  // ⇒ 请求激活之前必须先了结手势（泵消息，把挂起的 UP 派发掉）。
  SettleMouseGesture(200, 0);
  // 捕获一并交还（§21.15 起保留的防御）：让 comctl32 在窗口还活着的时候走完
  // WM_CAPTURECHANGED。Enter 路径本来就没有捕获，这一句对它无副作用。
  if (list_ != nullptr && GetCapture() == list_) ReleaseCapture();

  // F15 实证顺序：交还焦点 → 隐藏本窗口 → 注入。顺序不能换：
  // 焦点还留在本窗口时注入，内容会打进自己。
  SetForegroundWindow(host);
  bool ready = WaitForForeground(host, 300);
  if (!ready) {
    // 前台锁：本进程刚刚还是前台，切换偶尔被拒；再了结一次手势后重试（best-effort）。
    SettleMouseGesture(300, 30);
    SetForegroundWindow(host);
    ready = WaitForForeground(host, 300);
  }
  if (!ready) {
    if (status_ != nullptr) SetStatusText(status_, L"上屏失败：没能把焦点交还给原窗口");
    return false;
  }
  // 复核：等待期间用户可能已把焦点挪到别的窗口。此时既不该隐藏自己（会被当成崩溃），
  // 更不能注入——SendTextToForeground 打的是「当前前台」，盲打会把内容写进别人窗口。
  if (!IsForegroundOf(host)) {
    if (status_ != nullptr) SetStatusText(status_, L"上屏失败：焦点已切到其他窗口，已取消");
    return false;
  }
  ShowWindow(hwnd_, SW_HIDE);  // 自动关闭：常驻托盘，只隐藏不销毁（与 WM_CLOSE 同语义）
  // 隐藏前台窗口可能让前台短暂变成 0 或别人：注入前再确认一次，否则内容会打到任意窗口。
  if (!WaitForForeground(host, 120)) {
    ShowWindow(hwnd_, SW_SHOW);
    SetForegroundWindow(hwnd_);
    if (status_ != nullptr) SetStatusText(status_, L"上屏失败：隐藏后焦点未能交还给原窗口");
    return false;
  }
  std::wstring used;
  if (!SendTextToForeground(text, inject_mode_, &used)) {
    ShowWindow(hwnd_, SW_SHOW);
    SetForegroundWindow(hwnd_);
    if (status_ != nullptr) SetStatusText(status_, L"上屏失败：无法写入宿主窗口");
    return false;
  }
  return true;
}

bool ManagerWindow::ActivatePhraseAt(int row) {
  if (session_ == nullptr || list_ == nullptr || row < 0) return false;
  if (row >= ListView_GetItemCount(list_)) return false;
  LVITEMW item{};
  item.mask = LVIF_PARAM;
  item.iItem = row;
  if (!ListView_GetItem(list_, &item)) return false;
  const int64_t id = static_cast<int64_t>(item.lParam);
  const phrasecore::Phrase* phrase = session_->library().FindPhrase(id);
  if (phrase == nullptr || phrase->content.empty()) {
    if (status_ != nullptr) SetStatusText(status_, L"这条短语没有可以上屏的内容");
    return false;
  }
  return DeliverText(phrase->content);
}

bool ManagerWindow::SendSelectedPhrase() {
  if (session_ == nullptr || list_ == nullptr) return false;
  int row = ListView_GetNextItem(list_, -1, LVNI_SELECTED);
  if (row < 0) row = ListView_GetNextItem(list_, -1, LVNI_FOCUSED);
  if (row < 0 && ListView_GetItemCount(list_) > 0) row = 0;
  return ActivatePhraseAt(row);
}

void ManagerWindow::FocusTree() {
  if (tree_ == nullptr) return;
  HTREEITEM sel = TreeView_GetSelection(tree_);
  if (sel == nullptr) sel = TreeView_GetRoot(tree_);
  if (sel != nullptr) TreeView_SelectItem(tree_, sel);
  SetFocus(tree_);
}

void ManagerWindow::FocusList() {
  if (list_ == nullptr) return;
  SetFocus(list_);
  // RefreshList 不设选中；焦点进列表时补第一行，保证「上下调整选中」总有起点。
  if (ListView_GetItemCount(list_) > 0 && ListView_GetNextItem(list_, -1, LVNI_SELECTED) < 0) {
    ListView_SetItemState(list_, 0, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
    ListView_EnsureVisible(list_, 0, FALSE);
  }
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
      switch (id) {
        case kCmdPhraseNew:
          NewPhrase();
          return 0;
        case kCmdPhraseEdit:
          EditPhrase();
          return 0;
        case kCmdPhraseDelete:
          DeletePhrase();
          return 0;
        case kCmdPhraseUp:
          MoveSelectedPhrase(-1);
          return 0;
        case kCmdPhraseDown:
          MoveSelectedPhrase(+1);
          return 0;
        case kCmdCategoryNew:
          NewCategory();
          return 0;
        case kCmdCategoryRename:
          RenameCategory();
          return 0;
        case kCmdCategoryDelete:
          DeleteCategory();
          return 0;
        case kCmdAbout:
          ShowAbout();
          return 0;
        default:
          break;
      }
      // 1001/1002（导入导出）留给 Task 7。
      return 0;
    }

    case WM_INITMENUPOPUP: {
      // lParam 低字 = 弹出菜单索引；高字非 0 表示系统（窗口）菜单，不处理。
      if (HIWORD(lp) == 0) OnInitMenuPopup(reinterpret_cast<HMENU>(wp));
      return 0;
    }

    case kMsgDeliverRow: {
      // 双击已从 comctl32 的鼠标帧解耦到这里：栈上不再有 comctl32 帧。
      // 下面两道保险是排查崩溃期间加的（当时怀疑 comctl32 在「持有捕获、按键未释放、
      // 窗口却消失」时继续跑它的鼠标状态机）。§21.16 已把那轮崩溃定性为验收脚本
      // 跨进程回读状态栏自伤、产品侧无缺陷 ⇒ 这两道保险是否仍必要未验证，先保留，
      // 待独立实验判定后再决定去留。
      // 前提不变：NM_DBLCLK 到达时第二个 WM_LBUTTONDOWN 已被处理，ListView 已 SetCapture，
      // 物理键还没松。这个状态下切前台或隐藏窗口最危险。两条硬前提，缺一不可：
      //  ① 等物理键真的松开。GetAsyncKeyState 读硬件状态，不依赖消息队列，不需要泵消息；
      //  ② 趁窗口仍可见、按键已松开，把这一帧残留的消息（双击序列最后一个 WM_LBUTTONUP、
      //     重绘、悬停）当场派发干净，别把它们留到 SW_HIDE 之后去打一个已消失的 listview。
      for (int waited = 0; waited < 1000; waited += 5) {
        if ((GetAsyncKeyState(VK_LBUTTON) & 0x8000) == 0) break;
        Sleep(5);
      }
      MSG pending;
      while (PeekMessageW(&pending, nullptr, 0, 0, PM_REMOVE)) {
        if (pending.message == WM_QUIT) {
          PostQuitMessage(static_cast<int>(pending.wParam));
          return 0;
        }
        TranslateMessage(&pending);
        DispatchMessageW(&pending);
      }
      // ③ 等鼠标手势彻底了结（§21.19）：双击序列的最后一个 WM_LBUTTONUP 可能在
      //    上面那次排空之后才到；只要它还没被本线程派发，队列里就还挂着 WM_LBUTTONUP，
      //    向别的进程请求激活会被系统挂起（前台短暂为 NULL）⇒ 上屏在切前台那步失败。
      //    这里照旧泵消息，直到队列里不再挂 WM_LBUTTONUP，并留 30ms 缓冲给系统输入线程。
      const bool settled = SettleMouseGesture(300, 30);
      ActivatePhraseAt(static_cast<int>(wp));
      return 0;
    }

    case WM_NOTIFY: {
      auto* hdr = reinterpret_cast<NMHDR*>(lp);
      if (hdr == nullptr) return 0;
      if (hdr->hwndFrom == tree_ && hdr->code == TVN_SELCHANGEDW) {
        if (!syncing_tree_) OnTreeSelection(reinterpret_cast<NMTREEVIEWW*>(lp));
        return 0;
      }
      // 原地拖拽起点：LVN_BEGINDRAG 的 lParam 是 NMLISTVIEW（官方文档：只有 iItem 有效，
      // 其余成员为 0），它才是被拖行的权威来源；起点坐标另取 GetCursorPos，仅供插入线几何用。
      // 双击行 = 上屏（用户核心交互）。lParam 是 NMITEMACTIVATE，iItem = 双击行。
      if (hdr->hwndFrom == list_ && hdr->code == NM_DBLCLK) {
        auto* nmia = reinterpret_cast<LPNMITEMACTIVATE>(lp);
        const int row = nmia != nullptr ? nmia->iItem : -1;
        // 不在这里直接上屏：本通知仍在 comctl32 的鼠标派发帧内，切前台+泵消息会
        // 重入 comctl32（见 kMsgDeliverRow 注释）。只把行号投递出去，立即退栈。
        if (row >= 0) PostMessageW(hwnd, kMsgDeliverRow, static_cast<WPARAM>(row), 0);
        return 0;
      }
      if (hdr->hwndFrom == list_ && hdr->code == LVN_BEGINDRAG) {
        auto* nmv = reinterpret_cast<LPNMLISTVIEW>(lp);
        POINT screen{};
        GetCursorPos(&screen);  // 失败时 screen 保持 {0,0}，iItem 有效即可起拖
        OnListBeginDrag(nmv != nullptr ? nmv->iItem : -1, screen);
        return 0;
      }
      // 本 SDK 的 commctrl.h 不提供 TVN_DRAGGING / TVN_ENDDRAG（已 grep 证实），
      // 因此树拖拽降级为：TVN_BEGINDRAG 取被拖节点 → 主窗口 SetCapture → 自处理
      // WM_MOUSEMOVE / WM_LBUTTONUP。偏差登记见 worker 报告。
      if (hdr->hwndFrom == tree_ && hdr->code == TVN_BEGINDRAGW) {
        OnTreeBeginDrag(hdr);
        return 0;
      }
      return 0;
    }

    case WM_MOUSEMOVE:
      if (drag_kind_ != DragKind::kNone) {
        OnDragMouseMove();
        return 0;
      }
      break;

    case WM_LBUTTONUP:
      if (drag_kind_ != DragKind::kNone) {
        OnDragButtonUp();
        return 0;
      }
      break;

    case WM_CAPTURECHANGED:
      if (drag_kind_ != DragKind::kNone) EndDragCapture();  // 捕获被外力夺走：直接放弃本次拖拽
      break;

    case WM_SYSKEYDOWN:
      if ((wp == VK_UP || wp == VK_DOWN) && (GetKeyState(VK_MENU) & 0x8000) != 0) {
        if (OnSortHotkey(wp == VK_UP ? -1 : +1)) return 0;
      }
      break;

    case WM_CLOSE:
      ShowWindow(hwnd, SW_HIDE);  // 常驻托盘：关闭只隐藏
      return 0;

    case WM_DESTROY:
      if (fg_hook_ != nullptr) {
        UnhookWinEvent(fg_hook_);
        fg_hook_ = nullptr;
      }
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
    // 子类化列表：Alt+Up / Alt+Down 的键盘消息只投递给有焦点的子窗口，
    // 父窗口收不到（main.cpp 无 accel 表，消息循环也无 TranslateAcceleratorW）。
    // 原过程存进 list_proc_，析构时还原；不使用 GWLP_USERDATA（ListView 自己占用）。
    list_proc_ = reinterpret_cast<WNDPROC>(
        SetWindowLongPtrW(list_, GWLP_WNDPROC,
                          reinterpret_cast<LONG_PTR>(&ManagerWindow::ListSubclassProc)));
  }

  if (tree_ != nullptr) {
    // 左右切焦点必须吃掉树自己的 VK_LEFT（折叠）/VK_RIGHT（展开）语义，故同样子类化。
    tree_proc_ = reinterpret_cast<WNDPROC>(
        SetWindowLongPtrW(tree_, GWLP_WNDPROC,
                          reinterpret_cast<LONG_PTR>(&ManagerWindow::TreeSubclassProc)));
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
  // 重建后的真实选中项回写镜像与 Session（Task 4 note n-2：选择被重置时二者不能失同步）。
  if (target != nullptr) {
    TVITEMW item{};
    item.mask = TVIF_PARAM;
    item.hItem = target;
    if (TreeView_GetItem(tree_, &item)) {
      current_category_id_ = static_cast<int64_t>(item.lParam);
      session_->SetSelectedCategory(current_category_id_);
    }
  }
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
  // 1104/1105 位于「短语」子菜单，EnableMenuItem 不递归子菜单，必须逐个子菜单下发。
  if (hwnd_ != nullptr) {
    HMENU bar = GetMenu(hwnd_);
    if (bar != nullptr) {
      const UINT flag = query.empty() ? MF_ENABLED : MF_GRAYED;
      const int count = GetMenuItemCount(bar);
      for (int i = 0; i < count; ++i) {
        HMENU sub = GetSubMenu(bar, i);
        if (sub == nullptr) continue;
        EnableMenuItem(sub, kCmdPhraseUp, MF_BYCOMMAND | flag);
        EnableMenuItem(sub, kCmdPhraseDown, MF_BYCOMMAND | flag);
      }
      DrawMenuBar(hwnd_);
    }
  }

  RefreshList();
  RefreshEmptyState();
  RefreshStatus();
}

void ManagerWindow::OnTreeSelection(NMTREEVIEWW* tv) {
  if (session_ == nullptr || tv == nullptr) return;
  current_category_id_ = static_cast<int64_t>(tv->itemNew.lParam);
  session_->SetSelectedCategory(current_category_id_);
  RefreshList();
  RefreshEmptyState();
  RefreshStatus();
}

namespace {

// 破坏性操作确认：TaskDialogIndirect 失败退 MessageBoxW(MB_YESNO)；默认「否」。
bool ConfirmDestructive(HWND owner, const wchar_t* instruction, const std::wstring& content) {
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

}  // namespace

void ManagerWindow::OnInitMenuPopup(HMENU menu) {
  if (menu == nullptr) return;
  const bool has_phrase = SelectedPhraseId() > 0;
  const bool has_category = current_category_id_ > 0;  // 全部/默认分类不可编辑
  EnableMenuItem(menu, kCmdPhraseEdit, MF_BYCOMMAND | (has_phrase ? MF_ENABLED : MF_GRAYED));
  EnableMenuItem(menu, kCmdPhraseDelete, MF_BYCOMMAND | (has_phrase ? MF_ENABLED : MF_GRAYED));
  EnableMenuItem(menu, kCmdCategoryRename,
                 MF_BYCOMMAND | (has_category ? MF_ENABLED : MF_GRAYED));
  EnableMenuItem(menu, kCmdCategoryDelete,
                 MF_BYCOMMAND | (has_category ? MF_ENABLED : MF_GRAYED));
}

int64_t ManagerWindow::SelectedPhraseId() const {
  if (list_ == nullptr) return 0;
  const int index = ListView_GetNextItem(list_, -1, LVNI_SELECTED);
  if (index < 0) return 0;
  LVITEMW item{};
  item.mask = LVIF_PARAM;
  item.iItem = index;
  if (!ListView_GetItem(list_, &item)) return 0;
  return static_cast<int64_t>(item.lParam);
}

void ManagerWindow::SelectPhrase(int64_t id) {
  if (list_ == nullptr || id <= 0) return;
  const int count = ListView_GetItemCount(list_);
  for (int i = 0; i < count; ++i) {
    LVITEMW item{};
    item.mask = LVIF_PARAM;
    item.iItem = i;
    if (!ListView_GetItem(list_, &item)) continue;
    if (static_cast<int64_t>(item.lParam) != id) continue;
    ListView_SetItemState(list_, i, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
    ListView_EnsureVisible(list_, i, FALSE);
    return;
  }
}

void ManagerWindow::NewPhrase() {
  if (session_ == nullptr || hwnd_ == nullptr) return;

  std::vector<int64_t> before;
  before.reserve(session_->library().phrases.size());
  for (const phrasecore::Phrase& p : session_->library().phrases) before.push_back(p.id);

  fluxmanager::PhraseDialogSeed seed;
  seed.category_id = current_category_id_ > 0 ? current_category_id_ : 0;
  fluxmanager::PhraseDialogResult result;
  if (!fluxmanager::ShowPhraseDialog(hwnd_, dpi_, false, session_->library(), seed, &result)) {
    return;
  }
  if (!session_->AddPhrase(result.content, result.code, result.category_id)) {
    RefreshStatus();
    return;
  }

  RefreshList();
  RefreshEmptyState();
  RefreshStatus();

  // 新 id = 与调用前 id 集合的差；Search/分类过滤可能让新条目不可见，此时仅尝试选中。
  int64_t created = 0;
  for (const phrasecore::Phrase& p : session_->library().phrases) {
    if (std::find(before.begin(), before.end(), p.id) == before.end()) {
      created = p.id;
      break;
    }
  }
  if (created > 0) SelectPhrase(created);
}

void ManagerWindow::EditPhrase() {
  if (session_ == nullptr || hwnd_ == nullptr) return;
  const int64_t id = SelectedPhraseId();
  if (id <= 0) return;
  const phrasecore::Phrase* phrase = session_->library().FindPhrase(id);
  if (phrase == nullptr) return;
  const int64_t old_category_id = phrase->category_id;

  fluxmanager::PhraseDialogSeed seed;
  seed.content = phrase->content;
  seed.code = phrase->code;
  seed.category_id = phrase->category_id;
  fluxmanager::PhraseDialogResult result;
  if (!fluxmanager::ShowPhraseDialog(hwnd_, dpi_, true, session_->library(), seed, &result)) {
    return;
  }

  bool ok = session_->UpdatePhrase(id, result.content, result.code);
  if (ok && result.category_id != old_category_id) {
    ok = session_->MovePhrase(id, result.category_id);
  }
  RefreshList();
  RefreshEmptyState();
  RefreshStatus();
  if (ok) SelectPhrase(id);  // 保持原 id 选中（计划 §10 Task 5 第 5 条）
}

void ManagerWindow::DeletePhrase() {
  if (session_ == nullptr || hwnd_ == nullptr) return;
  const int64_t id = SelectedPhraseId();
  if (id <= 0) return;
  const phrasecore::Phrase* phrase = session_->library().FindPhrase(id);
  if (phrase == nullptr) return;

  std::wstring preview = phrase->content;
  constexpr size_t kPreviewLimit = 40;
  if (preview.size() > kPreviewLimit) preview = preview.substr(0, kPreviewLimit) + L"…";
  const std::wstring content = L"「" + preview + L"」将被永久删除，此操作不可撤销。";
  if (!ConfirmDestructive(hwnd_, L"删除短语", content)) return;

  if (!session_->DeletePhrase(id)) {
    RefreshStatus();
    return;
  }
  RefreshList();
  RefreshEmptyState();
  RefreshStatus();
}

void ManagerWindow::NewCategory() {
  if (session_ == nullptr || hwnd_ == nullptr) return;

  fluxmanager::CategoryDialogSeed seed;
  seed.parent_id = current_category_id_ > 0 ? current_category_id_ : 0;
  fluxmanager::CategoryDialogResult result;
  if (!fluxmanager::ShowCategoryDialog(hwnd_, dpi_, false, session_->library(), 0, seed,
                                       &result)) {
    return;
  }
  if (!session_->AddCategory(result.name, result.parent_id)) {
    RefreshStatus();
    return;
  }
  RefreshTree();
  RefreshList();
  RefreshEmptyState();
  RefreshStatus();
}

void ManagerWindow::RenameCategory() {
  if (session_ == nullptr || hwnd_ == nullptr) return;
  const int64_t id = current_category_id_;
  if (id <= 0) return;  // 全部/默认分类不可重命名
  const phrasecore::Category* category = session_->library().FindCategory(id);
  if (category == nullptr) return;

  fluxmanager::CategoryDialogSeed seed;
  seed.name = category->name;
  seed.parent_id = category->parent_id;
  fluxmanager::CategoryDialogResult result;
  if (!fluxmanager::ShowCategoryDialog(hwnd_, dpi_, true, session_->library(), id, seed, &result)) {
    return;
  }
  if (!session_->RenameCategory(id, result.name)) {
    RefreshStatus();
    return;
  }
  RefreshTree();  // 树按 id 还原选中
  RefreshList();  // 搜索态下列表仍显示旧分类名，必须三刷
  RefreshEmptyState();
  RefreshStatus();
}

void ManagerWindow::DeleteCategory() {
  if (session_ == nullptr || hwnd_ == nullptr) return;
  const int64_t id = current_category_id_;
  if (id <= 0) return;  // 全部/默认分类不可删除
  const phrasecore::Category* category = session_->library().FindCategory(id);
  if (category == nullptr) return;

  // 与 Library::DeleteCategory 的实现一致：只统计直接成员 / 直接子分类。
  size_t phrase_count = 0;
  for (const phrasecore::Phrase& p : session_->library().phrases) {
    if (p.category_id == id) ++phrase_count;
  }
  size_t child_count = 0;
  for (const phrasecore::Category& c : session_->library().categories) {
    if (c.parent_id == id) ++child_count;
  }
  const std::wstring content = L"「" + category->name + L"」删除后：" +
                               std::to_wstring(phrase_count) + L" 条短语将归入默认分类、" +
                               std::to_wstring(child_count) + L" 个子分类将提升为顶级；此操作不可撤销。";
  if (!ConfirmDestructive(hwnd_, L"删除分类", content)) return;

  if (!session_->DeleteCategory(id)) {
    RefreshStatus();
    return;
  }
  RefreshTree();  // 选中项已消失，RefreshTree 会回落到根并回写镜像
  RefreshList();
  RefreshEmptyState();
  RefreshStatus();
}

void ManagerWindow::ShowAbout() {
  if (hwnd_ == nullptr) return;
  const std::wstring version = fluxmanager::FormatVersion();
  TaskDialogWrap(hwnd_, L"关于 FluxPhrase", version.c_str(), L"M2 管理窗口", TDCBF_OK_BUTTON);
}

// ---- 排序（Task 6）----

// scope 一律按显示序（sort 升序、同 sort 按 id 升序）构造，与列表/树的呈现顺序同源；
// 且必须是 scope 的**全量**成员，不能取 visible()（D-4）。
std::vector<int64_t> ManagerWindow::ScopePhraseIds(int64_t category_id) const {
  if (session_ == nullptr) return std::vector<int64_t>();
  std::vector<SortKey> keys;
  keys.reserve(session_->library().phrases.size());
  for (const phrasecore::Phrase& p : session_->library().phrases) {
    SortKey key;
    key.id = p.id;
    key.sort = static_cast<int>(p.sort);
    keys.push_back(key);
  }
  // fixup3 F2：桶成员改由纯函数 FilterBucketIds 产出（原内联的 owner 判断即它的职责）。
  // 喂进去的对已按全局显示序排列，FilterBucketIds 保持输入序，
  // 返回值就是界面上同类行自上而下的顺序 —— 混合视图分桶重排的前提（见 test_drag_sort :293）。
  const std::vector<int64_t> display_order = OrderIdsByDisplay(keys);
  std::vector<std::pair<int64_t, int64_t>> id_owner;
  id_owner.reserve(display_order.size());
  for (int64_t id : display_order) {
    const phrasecore::Phrase* phrase = session_->library().FindPhrase(id);
    if (phrase == nullptr) continue;  // 归属查不到的行不进任何桶，免得凭空造出成员
    id_owner.emplace_back(id, phrase->category_id);
  }
  return FilterBucketIds(id_owner, category_id);
}

std::vector<int64_t> ManagerWindow::ScopeCategoryIds(int64_t parent_id) const {
  if (session_ == nullptr) return std::vector<int64_t>();
  std::vector<SortKey> keys;
  keys.reserve(session_->library().categories.size());
  for (const phrasecore::Category& c : session_->library().categories) {
    SortKey key;
    key.id = c.id;
    key.sort = static_cast<int>(c.sort);
    keys.push_back(key);
  }
  // 与 ScopePhraseIds 同构（fixup3 F2 一并接线）：兄弟分类的树序 = 该 parent_id 桶的显示序。
  const std::vector<int64_t> display_order = OrderIdsByDisplay(keys);
  std::vector<std::pair<int64_t, int64_t>> id_owner;
  id_owner.reserve(display_order.size());
  for (int64_t id : display_order) {
    const phrasecore::Category* category = session_->library().FindCategory(id);
    if (category == nullptr) continue;
    id_owner.emplace_back(id, category->parent_id);
  }
  return FilterBucketIds(id_owner, parent_id);
}

bool ManagerWindow::IsSearchActive() const {
  return search_ != nullptr && GetWindowTextLengthW(search_) > 0;
}

void ManagerWindow::SetDragHint(const wchar_t* hint) {
  if (status_ == nullptr || hint == nullptr) return;
  SetStatusText(status_, std::wstring(hint));
}

void ManagerWindow::MoveSelectedPhrase(int delta) {
  if (session_ == nullptr || list_ == nullptr) return;
  const int64_t id = SelectedPhraseId();
  if (id <= 0) return;
  const phrasecore::Phrase* phrase = session_->library().FindPhrase(id);
  if (phrase == nullptr) return;

  const std::vector<int64_t> scope = ScopePhraseIds(phrase->category_id);
  const std::vector<int64_t> next = fluxmanager::MoveWithin(scope, id, delta);
  if (next == scope) {
    RefreshStatus();  // 已在边界：顺序未变，不写盘、不改选中（Step3 第 4 条）
    return;
  }
  // 失败（含 D-5 搜索态守卫）只刷状态栏，让 session 的 last_error 可见。
  if (!session_->ReorderPhrases(phrase->category_id, next)) {
    RefreshStatus();
    return;
  }
  RefreshList();
  RefreshEmptyState();
  RefreshStatus();
  SelectPhrase(id);  // 恢复选中并 EnsureVisible
}

bool ManagerWindow::OnSortHotkey(int delta) {
  if (session_ == nullptr || list_ == nullptr) return false;
  if (SelectedPhraseId() <= 0) return false;
  MoveSelectedPhrase(delta);
  return true;
}

LRESULT CALLBACK ManagerWindow::ListSubclassProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
  HWND parent = GetParent(hwnd);
  ManagerWindow* self = nullptr;
  if (parent != nullptr) {
    self = reinterpret_cast<ManagerWindow*>(GetWindowLongPtrW(parent, GWLP_USERDATA));
  }
  if (self != nullptr && (msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN)) {
    const bool alt = (GetKeyState(VK_MENU) & 0x8000) != 0;
    const bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
    // Alt+Up / Alt+Down：排序（Task 6）。
    if ((wp == VK_UP || wp == VK_DOWN) && alt) {
      if (self->OnSortHotkey(wp == VK_UP ? -1 : +1)) return 0;
    }
    if (!alt && !ctrl) {
      // 左右 = 焦点在「短语列表」与「分类树」之间切换。报表视图下左右本来只挪列，
      // 用户要的焦点切换收不到任何消息，所以这里直接吃掉。
      if (wp == VK_LEFT) {
        self->FocusTree();
        return 0;
      }
      if (wp == VK_RIGHT) {
        self->FocusList();
        return 0;
      }
      // 回车 = 上屏（无需鼠标双击）。失败时状态栏已给原因，仍消费按键避免系统提示音。
      if (wp == VK_RETURN) {
        self->SendSelectedPhrase();
        return 0;
      }
      if (wp == VK_ESCAPE) {
        ShowWindow(self->hwnd_, SW_HIDE);
        return 0;
      }
    }
  }
  WNDPROC original = self != nullptr ? self->list_proc_ : nullptr;
  if (original != nullptr) return CallWindowProcW(original, hwnd, msg, wp, lp);
  return DefWindowProcW(hwnd, msg, wp, lp);
}

LRESULT CALLBACK ManagerWindow::TreeSubclassProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
  HWND parent = GetParent(hwnd);
  ManagerWindow* self = nullptr;
  if (parent != nullptr) {
    self = reinterpret_cast<ManagerWindow*>(GetWindowLongPtrW(parent, GWLP_USERDATA));
  }
  if (self != nullptr && (msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN) &&
      (GetKeyState(VK_MENU) & 0x8000) == 0 && (GetKeyState(VK_CONTROL) & 0x8000) == 0) {
    // 上下留给树自己（上下选分类、展开折叠）；左右一律切焦点：右离开树去列表。
    if (wp == VK_RIGHT) {
      self->FocusList();
      return 0;
    }
    if (wp == VK_LEFT) {
      self->FocusTree();  // 已在树上：吃掉左键，避免它顺手折叠当前分类
      return 0;
    }
    if (wp == VK_RETURN) {
      self->FocusList();
      return 0;
    }
    if (wp == VK_ESCAPE) {
      ShowWindow(self->hwnd_, SW_HIDE);
      return 0;
    }
  }
  WNDPROC original = self != nullptr ? self->tree_proc_ : nullptr;
  if (original != nullptr) return CallWindowProcW(original, hwnd, msg, wp, lp);
  return DefWindowProcW(hwnd, msg, wp, lp);
}

void ManagerWindow::OnListBeginDrag(int i_item, POINT screen_pt) {
  drag_kind_ = DragKind::kNone;
  if (session_ == nullptr || list_ == nullptr || hwnd_ == nullptr) return;
  // Step3 第 6 条：搜索态不启动捕获。fixup2 F2：拒绝必须可见，不能静默 return。
  if (IsSearchActive()) {
    SetDragHint(DragRejectHint(DragReject::kSearchActive));
    return;
  }
  if (ListView_GetItemCount(list_) <= 0) {
    SetDragHint(DragRejectHint(DragReject::kEmptyList));
    return;
  }
  // fixup2 F1：「全部短语」视图不再拒绝起拖。语义 = 被拖行**所属分类分桶内**重排：
  // scope 取该分类的全量有序 id（D-4），落点只在同分类行计算（见 OnDragMouseMove），
  // 提交走同一条 ReorderPhrases(owner) 路径，与单分类视图完全一致。

  // 坐标只用于插入线几何与兜底命中；被拖行以通知结构的 iItem 为准（D-F1/D-F2）。
  POINT client = screen_pt;
  ScreenToClient(list_, &client);
  const ListHitProbe probe = ProbeListHit(list_, client);
  const int anchor = ListDragAnchor(i_item, probe.hit_index);
  if (anchor < 0) {
    SetDragHint(DragRejectHint(DragReject::kRowUnresolved));
    return;
  }
  const int64_t id = GetListItemId(list_, anchor);
  if (id <= 0) {
    SetDragHint(DragRejectHint(DragReject::kRowUnresolved));
    return;
  }
  const phrasecore::Phrase* phrase = session_->library().FindPhrase(id);
  if (phrase == nullptr) {
    SetDragHint(DragRejectHint(DragReject::kRowUnresolved));
    return;
  }

  drag_item_id_ = id;
  drag_scope_owner_ = phrase->category_id;  // 一律取行自身的分类，不取 current_category_id_
  drag_scope_ids_ = ScopePhraseIds(phrase->category_id);
  drag_from_index_ = IndexOfId(drag_scope_ids_, id);
  if (drag_from_index_ < 0) {
    drag_scope_ids_.clear();
    SetDragHint(DragRejectHint(DragReject::kRowUnresolved));
    return;
  }
  drag_insert_index_ = drag_from_index_;
  drag_mark_row_ = anchor;
  drag_mark_after_ = false;
  drag_inside_ = true;
  drag_same_scope_ = true;
  drag_mark_shown_ = false;
  drag_kind_ = DragKind::kList;
  SetCapture(hwnd_);  // 捕获设在主窗口：移动与抬起消息都落到 HandleMessage
}

void ManagerWindow::OnTreeBeginDrag(NMHDR* hdr) {
  drag_kind_ = DragKind::kNone;
  if (session_ == nullptr || tree_ == nullptr || hwnd_ == nullptr) return;
  auto* tv = reinterpret_cast<NMTREEVIEWW*>(hdr);
  HTREEITEM item = tv != nullptr ? tv->itemOld.hItem : nullptr;
  if (item == nullptr) item = TreeView_GetSelection(tree_);
  // fixup3 F1（m-1）：通知里没带 hItem、回退也取不到选中项时，同样是「被拒绝的拖拽」，
  // 必须给出可见原因；裸 return 只剩「拖了没反应」。上面的三个 null 守卫是窗口销毁退化态，不算拒绝路径。
  if (item == nullptr) {
    SetDragHint(DragRejectHint(DragReject::kTreeNodeUnresolved));
    return;
  }
  const int64_t id = GetTreeItemId(tree_, item);
  // 根「全部短语」与「默认分类」不是真实分类，不参与重排。fixup2 F2：拒绝必须可见。
  if (id <= 0) {
    SetDragHint(DragRejectHint(DragReject::kNotCategory));
    return;
  }
  const phrasecore::Category* category = session_->library().FindCategory(id);
  if (category == nullptr) {
    SetDragHint(DragRejectHint(DragReject::kNotCategory));
    return;
  }

  drag_item_id_ = id;
  drag_scope_owner_ = category->parent_id;
  drag_scope_ids_ = ScopeCategoryIds(category->parent_id);
  drag_from_index_ = IndexOfId(drag_scope_ids_, id);
  if (drag_from_index_ < 0) {
    drag_scope_ids_.clear();
    SetDragHint(DragRejectHint(DragReject::kRowUnresolved));
    return;
  }
  drag_insert_index_ = drag_from_index_;
  drag_mark_row_ = -1;  // 树没有插入线 API
  drag_mark_after_ = false;
  drag_inside_ = true;
  drag_same_scope_ = true;
  drag_mark_shown_ = false;
  drag_kind_ = DragKind::kTree;
  SetCapture(hwnd_);
}

void ManagerWindow::OnDragMouseMove() {
  if (drag_kind_ == DragKind::kNone || session_ == nullptr) return;
  POINT screen{};
  GetCursorPos(&screen);

  if (drag_kind_ == DragKind::kList) {
    POINT client = screen;
    ScreenToClient(list_, &client);
    const ListHitProbe probe = ProbeListHit(list_, client);
    drag_inside_ = probe.inside_bounds;
    // 列表拖拽恒在本 scope 桶内裁决（fixup2 F1）：混合视图的行序夹着别的分类，
    // 异类行按未命中处理，落点与插入线只认同分类行。
    drag_same_scope_ = true;
    const int64_t hit_id =
        probe.hit_index >= 0 ? GetListItemId(list_, probe.hit_index) : 0;
    const ListDropTarget previous{drag_insert_index_, drag_mark_row_, drag_mark_after_};
    const ListDropTarget target =
        ResolveListDropTarget(probe, hit_id, client.y, drag_scope_ids_,
                              IsSingleCategoryView(current_category_id_), previous);
    drag_insert_index_ = target.insert_index;
    drag_mark_row_ = target.mark_row;
    drag_mark_after_ = target.mark_after;
    // 插入线锚定落点所在可见行；界外或无落点则清除。
    if (drag_inside_ && drag_insert_index_ >= 0 && drag_mark_row_ >= 0) {
      ShowListInsertMark(list_, drag_mark_row_, drag_mark_after_);
      drag_mark_shown_ = true;
    } else if (drag_mark_shown_) {
      ShowListInsertMark(list_, -1, false);
      drag_mark_shown_ = false;
    }
    return;
  }

  // 树：只允许同父级重排（Step3 第 5 条）。命中他父级节点 → 跨 scope 只提示；
  // 未命中节点或落在界外 → 取消。树没有插入线 API，本棒不画线。
  POINT client = screen;
  ScreenToClient(tree_, &client);
  RECT bounds{};
  GetClientRect(tree_, &bounds);
  drag_inside_ = PtInRect(&bounds, client) != FALSE;
  const HTREEITEM target = HitTestTreeItem(tree_, client);
  if (target == nullptr) {
    drag_insert_index_ = -1;
    drag_same_scope_ = true;  // 未命中 = 取消语义：不得残留上一帧的跨父级状态（m-3）
    return;
  }
  const int64_t target_id = GetTreeItemId(tree_, target);
  const phrasecore::Category* target_cat = session_->library().FindCategory(target_id);
  drag_same_scope_ = target_cat != nullptr && target_cat->parent_id == drag_scope_owner_;
  RECT row{};
  if (GetTreeItemRect(tree_, target, &row)) {
    drag_insert_index_ =
        RowInsertIndex(IndexOfId(drag_scope_ids_, target_id), client.y, row.top, row.bottom);
  } else {
    drag_insert_index_ = -1;
  }
}

void ManagerWindow::OnDragButtonUp() {
  if (drag_kind_ == DragKind::kNone || session_ == nullptr) return;
  const DragKind kind = drag_kind_;
  const std::vector<int64_t> scope = drag_scope_ids_;
  const int from = drag_from_index_;
  const int64_t moved_id = drag_item_id_;
  const int64_t owner = drag_scope_owner_;
  const DragDecision decision =
      DecideDrag(from, drag_insert_index_, static_cast<int>(scope.size()), drag_inside_,
                 drag_same_scope_);
  EndDragCapture();

  if (decision.action == DragAction::kCancel) {
    SetDragHint(kHintDragCancelled);  // fixup3 O1：语义仍是取消（计划 :908），只是别让上一帧残留
    return;
  }
  if (decision.action == DragAction::kCrossScope) {
    SetDragHint(kHintCrossScope);  // D-7：跨父级只提示，不执行
    return;
  }
  if (decision.action == DragAction::kNoChange) {
    RefreshStatus();
    return;
  }

  const std::vector<int64_t> next = ApplyDragOrder(scope, from, decision.insert_index);
  if (next == scope) return;  // 顺序未变：不写盘、不改选中
  const bool ok = kind == DragKind::kList ? session_->ReorderPhrases(owner, next)
                                          : session_->ReorderCategories(owner, next);
  if (!ok) {
    RefreshStatus();
    return;
  }
  if (kind == DragKind::kTree) RefreshTree();
  RefreshList();
  RefreshEmptyState();
  RefreshStatus();
  if (kind == DragKind::kList) SelectPhrase(moved_id);
}

void ManagerWindow::EndDragCapture() {
  if (drag_kind_ == DragKind::kList && drag_mark_shown_ && list_ != nullptr) {
    ShowListInsertMark(list_, -1, false);
  }
  drag_mark_shown_ = false;
  drag_kind_ = DragKind::kNone;
  drag_scope_ids_.clear();
  drag_item_id_ = 0;
  drag_scope_owner_ = 0;
  drag_from_index_ = -1;
  drag_insert_index_ = -1;
  drag_mark_row_ = -1;
  drag_mark_after_ = false;
  drag_inside_ = false;
  drag_same_scope_ = true;
  if (hwnd_ != nullptr && GetCapture() == hwnd_) ReleaseCapture();
}

}  // namespace fluxphrase::app
