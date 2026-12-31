#include "fluxconfig/I18n.h"
#include "ManagerWindow.h"

#include <commctrl.h>
#include <commdlg.h>
#include <psapi.h>
#include <windowsx.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

#include "AppLog.h"
#include "CategoryDialog.h"
#include "DragSort.h"
#include "PhraseDialog.h"
#include "TextSender.h"
#include "UiSupport.h"
#include "UiTheme.h"
#include "fluxmanager/DialogLogic.h"
#include "fluxmanager/ImportExport.h"
#include "fluxmanager/Layout.h"
#include "fluxmanager/Migration.h"
#include "fluxmanager/Paths.h"
#include "fluxmanager/Version.h"
#include "fluxtray/Tray.h"
#include "phrasecore/LibraryFile.h"
#include "phrasecore/LibraryMerge.h"

namespace fluxphrase::app {

namespace {

#ifndef WM_DPICHANGED
#define WM_DPICHANGED 0x02E0
#endif

constexpr wchar_t kWindowClass[] = L"FluxPhraseManagerWindow";

// M5 负控钩子：FLUXPHRASE_PERF_DELAY_MS 在计时窗口内注入人为延迟（毫秒）。
// 用途只有一个——证明性能判据能把「超标」判红（坏样本必须判红，plan §10.2）。
// 默认未设置 => 行为完全不变。
void ApplyPerfDelayForNegativeControl() {
  wchar_t buf[32] = {};
  const DWORD n = GetEnvironmentVariableW(L"FLUXPHRASE_PERF_DELAY_MS", buf, 32);
  if (n == 0 || n >= 32) return;
  int ms = 0;
  for (DWORD i = 0; i < n && buf[i] >= L'0' && buf[i] <= L'9'; ++i) ms = ms * 10 + (buf[i] - L'0');
  if (ms > 0) Sleep(static_cast<DWORD>(ms));
}

// M5 性能二分实验开关（仅实验用；默认行为 = A 棒现状，正式发布不设这些变量）：
//   FLUXPHRASE_LIST_VIRTUAL=0 -> 不加 LVS_OWNERDATA，回到 da43774 之前的逐行 InsertItem 列表
//   FLUXPHRASE_LIST_GETDISP=0 -> 保留 LVS_OWNERDATA，但不接管 LVN_GETDISPINFOW
// 用途：把「面板显隐每轮 +4.2 MB 固定阶跃」二分到 A 棒虚拟列表改造内部，还是显隐路径其余环节。
bool EnvSwitchOff(const wchar_t* name) {
  wchar_t buf[32] = {};
  const DWORD n = GetEnvironmentVariableW(name, buf, 32);
  if (n == 0 || n >= 32) return false;
  return buf[0] == L'0';
}

// M5 归因探针（仅实验用；FLUXPHRASE_WSLOG 未设时零开销）：
// 在显隐路径的每个消息边界把工作集/私有提交打进 app 日志，
// 用来把「每轮 +4.2 MB 固定阶跃」钉到具体某一次调用上，而不是靠推理猜。
// 走 GetProcAddress 而不是直接调 psapi.h 的宏：本项目 _WIN32_WINNT=0x0600 ⇒
// PSAPI_VERSION=1 ⇒ 宏会落到 psapi.dll，需要改工程链接项；K32 版本在 kernel32 里可直接取。
bool WsLogOn() {
  wchar_t buf[8] = {};
  return GetEnvironmentVariableW(L"FLUXPHRASE_WSLOG", buf, 8) != 0;
}

using GetProcessMemoryInfoFn = BOOL(WINAPI*)(HANDLE, PROCESS_MEMORY_COUNTERS*, DWORD);

void LogWs(const wchar_t* tag) {
  if (!WsLogOn()) return;
  static GetProcessMemoryInfoFn fn = []() -> GetProcessMemoryInfoFn {
    HMODULE k32 = GetModuleHandleW(L"kernel32.dll");
    if (k32 == nullptr) return nullptr;
    return reinterpret_cast<GetProcessMemoryInfoFn>(
        GetProcAddress(k32, "K32GetProcessMemoryInfo"));
  }();
  if (fn == nullptr) {
    LogToApp(logging::Level::kInfo, std::wstring(L"[perf] wslog_unavailable"));
    return;
  }
  PROCESS_MEMORY_COUNTERS_EX pmc{};
  pmc.cb = sizeof(pmc);
  if (!fn(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&pmc), sizeof(pmc))) {
    return;
  }
  LogToApp(logging::Level::kInfo,
           std::wstring(L"[perf] ws ") + tag +
               L" ws_kb=" + std::to_wstring(pmc.WorkingSetSize / 1024) +
               L" priv_kb=" + std::to_wstring(pmc.PrivateUsage / 1024));
}

// M5 后台静默内存（用户 2026-12-22 要求 ≤10 MB）：面板隐藏 / 纯托盘启动后主动收缩工作集。
// 任务管理器「内存」列读的是工作集口径；不收缩时静态模块+堆底约 13.4 MB，且关闭面板后
// 残留更高、要等系统慢慢回收。仅在「界面不可见」时机调用，不影响可见期峰值口径。
void TrimWorkingSetToIdle() {
  SetProcessWorkingSetSize(GetCurrentProcess(), static_cast<SIZE_T>(-1), static_cast<SIZE_T>(-1));
}

bool UseVirtualList() {
  static const bool value = !EnvSwitchOff(L"FLUXPHRASE_LIST_VIRTUAL");
  return value;
}

bool UseGetDispInfo() {
  static const bool value = !EnvSwitchOff(L"FLUXPHRASE_LIST_GETDISP");
  return value;
}
// 双击上屏的解耦消息。comctl32 在自己的鼠标帧内派发 NM_DBLCLK；在通知栈上直接切前台
// 并泵消息，剩余鼠标/重绘消息会被重入派回 ListView（排查期间观测到过 AppCrash）。
// 双击只投递本消息，等鼠标帧完整退栈后再真正上屏。
constexpr UINT kMsgDeliverRow = WM_APP + 1;
// M5 后台静默内存：隐藏后延迟一拍再做工作集收缩（躲开隐藏收尾里仍会触碰的页）。
constexpr UINT kMsgTrimIdle = WM_APP + 0x54;
// _WIN32_WINNT=0x0600 下 commctrl.h 不提供 WM_DPICHANGED 宏（0x02E0），手写常量。
constexpr UINT kDpiChangedMessage = 0x02E0;

// 控件 ID 与命令 ID 见计划 §9.3。
constexpr int kIdSearch = 2001;
constexpr int kIdTree = 2002;
constexpr int kIdList = 2003;
constexpr int kIdEmpty = 2004;
constexpr int kIdStatus = 2005;

// Task 7：导入 / 导出短语库（1001 / 1002 是早期规划预留的 ID）。
constexpr int kCmdImport = 1001;
constexpr int kCmdExport = 1002;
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
constexpr int kCmdSettings = 1401;  // M3：工具栏齿轮（设置卡入口）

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
    ins.item.mask = TVIF_TEXT | TVIF_PARAM | TVIF_IMAGE;
    ins.item.iImage = 0;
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

// M3：96dpi 逻辑像素 → 当前 dpi 物理像素（MulDiv 四舍五入）。
int Scale(int value, int dpi) { return MulDiv(value, dpi, 96); }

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
  if (search_ != nullptr && search_proc_ != nullptr) {
    SetWindowLongPtrW(search_, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(search_proc_));
    search_proc_ = nullptr;
  }
  if (settings_btn_ != nullptr && button_proc_ != nullptr) {
    SetWindowLongPtrW(settings_btn_, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(button_proc_));
  }
  if (new_btn_ != nullptr && button_proc_ != nullptr) {
    SetWindowLongPtrW(new_btn_, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(button_proc_));
  }
  if (add_category_btn_ != nullptr && button_proc_ != nullptr) {
    SetWindowLongPtrW(add_category_btn_, GWLP_WNDPROC,
                      reinterpret_cast<LONG_PTR>(button_proc_));
  }
  button_proc_ = nullptr;
  if (g_self == this) g_self = nullptr;
  if (font_ != nullptr) {
    DeleteObject(font_);
    font_ = nullptr;
  }
  HFONT extra_fonts[] = {list_text_font_, meta_font_, button_font_, sidebar_header_font_,
                         search_icon_font_, gear_icon_font_, plus_icon_font_};
  for (HFONT f : extra_fonts) {
    if (f != nullptr) DeleteObject(f);
  }
  list_text_font_ = meta_font_ = button_font_ = sidebar_header_font_ = nullptr;
  search_icon_font_ = gear_icon_font_ = plus_icon_font_ = nullptr;
  if (bg_brush_ != nullptr) {
    DeleteObject(bg_brush_);
    bg_brush_ = nullptr;
  }
  if (search_bg_brush_ != nullptr) {
    DeleteObject(search_bg_brush_);
    search_bg_brush_ = nullptr;
  }
  if (hwnd_ != nullptr) {
    DestroyWindow(hwnd_);
    hwnd_ = nullptr;
  }
  if (tree_pad_images_ != nullptr) {
    ImageList_Destroy(tree_pad_images_);
    tree_pad_images_ = nullptr;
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
  ApplyPerfDelayForNegativeControl();  // M5 负控钩子（默认无延迟）
  // M5 归因：面板创建分三段计时（窗体创建含 WM_CREATE 内的树+列表构建 / 首绘 / 合计）。
  // 计时起点放在负控钩子之后 ⇒ 负控注入的延迟不污染归因数据。
  const ULONGLONG t_show0 = GetTickCount64();
  if (hwnd_ != nullptr) {
    // 从宿主点回管理器时前台已是自己，缓存里必须留着上一个外部窗口；
    // IsOwnProcessWindow 会挡掉自己，所以这里照记不误。
    NoteExternalForeground(GetForegroundWindow());
    LogWs(L"r0_entry");
    // 复用窗口：每次唤起都重新贴到输入宿主的输入框附近。
    // M5 二分开关：FLUXPHRASE_NO_PLACE=1 跳过重贴（SetWindowPos），
    // FLUXPHRASE_NO_FOCUS=1 跳过 SetFocus，用来把「每轮 +4.2 MB」二分到显隐路径的具体环节。
    if (!EnvSwitchOff(L"FLUXPHRASE_NO_PLACE")) {
      RECT cur{};
      if (GetWindowRect(hwnd_, &cur)) {
        PlaceWindowNearAnchor(cur.right - cur.left, cur.bottom - cur.top);
      }
    }
    LogWs(L"r1_place");
    ShowWindow(hwnd_, SW_SHOW);
    LogWs(L"r2_showwin");
    SetForegroundWindow(hwnd_);
    LogWs(L"r3_setfg");
    if (!EnvSwitchOff(L"FLUXPHRASE_NO_FOCUS")) {
      FocusList();  // 焦点交给短语列表：↑↓ 选行、Enter 上屏
    }
    LogWs(L"r4_focus");
    return true;
  }
  if (instance == nullptr) {
    if (error != nullptr) *error = Tr(L"实例句柄为空");
    return false;
  }

  INITCOMMONCONTROLSEX icc{};
  icc.dwSize = static_cast<DWORD>(sizeof(icc));
  icc.dwICC = ICC_TREEVIEW_CLASSES | ICC_LISTVIEW_CLASSES | ICC_BAR_CLASSES | ICC_STANDARD_CLASSES;
  InitCommonControlsEx(&icc);

  dpi_ = SystemDpi();

  // M3：苹果风底色画刷（窗口类背景 + WM_CTLCOLOR* 共用）。
  if (bg_brush_ == nullptr) bg_brush_ = CreateSolidBrush(fluxui::kWindowBg);
  if (search_bg_brush_ == nullptr) search_bg_brush_ = CreateSolidBrush(fluxui::kSearchBg);

  WNDCLASSEXW wc{};
  wc.cbSize = static_cast<UINT>(sizeof(wc));
  wc.style = CS_HREDRAW | CS_VREDRAW | DropShadowClassStyle();
  // M5 阴影残留修复：不挂系统方形阴影（CS_DROPSHADOW）。
  // 面板本身已有自绘的分层软阴影（fluxshadow::Shadow，右侧/下侧那两条带），
  // 再叠一层 DWM 方形阴影 = 双重阴影；隐藏面板时 DWM 侧那层容易在屏幕右侧/下部留残影。
  // 只保留自绘软阴影。
  wc.lpfnWndProc = &ManagerWindow::WndProc;
  wc.hInstance = instance;
  // 窗口/任务栏图标：用 exe 内嵌的 logo 图标（与托盘、左上角标识同源）。
  wc.hIcon = static_cast<HICON>(
      LoadImageW(instance, MAKEINTRESOURCEW(fluxphrase::tray::kAppIconResourceId), IMAGE_ICON,
                 GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), LR_DEFAULTCOLOR));
  if (wc.hIcon == nullptr) wc.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
  wc.hIconSm = static_cast<HICON>(
      LoadImageW(instance, MAKEINTRESOURCEW(fluxphrase::tray::kAppIconResourceId), IMAGE_ICON,
                 GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_DEFAULTCOLOR));
  if (wc.hIconSm == nullptr) wc.hIconSm = LoadIconW(nullptr, IDI_APPLICATION);
  wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  wc.hbrBackground = bg_brush_ != nullptr
                         ? bg_brush_
                         : reinterpret_cast<HBRUSH>(static_cast<INT_PTR>(COLOR_WINDOW + 1));
  wc.lpszClassName = kWindowClass;
  if (RegisterClassExW(&wc) == 0 && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
    if (error != nullptr) *error = Tr(L"管理器窗口类注册失败");
    return false;
  }

  // M3 收窄批：660×540 逻辑尺寸（左右栏同步收窄）；WS_POPUP 无边框无标题栏，圆角由 RebuildRegion 裁。
  const int w = Scale(fluxmanager::kManagerDefaultWidth, dpi_);
  const int h = Scale(fluxmanager::kManagerDefaultHeight, dpi_);
  hwnd_ = CreateWindowExW(0, kWindowClass, Tr(L"FluxPhrase 短语管理器"), WS_POPUP | WS_CLIPCHILDREN,
                          0, 0, w, h, nullptr, nullptr, instance, this);
  if (hwnd_ == nullptr) {
    if (error != nullptr) *error = Tr(L"管理器窗口创建失败");
    return false;
  }
  // M5 归因：CreateWindowExW 同步触发 WM_CREATE ⇒ 树与列表都在这一步构建。
  const ULONGLONG t_win = GetTickCount64();
  shadow_.Create(hwnd_, 12);  // M3c Task 4: card drop shadow
  // 弹窗贴在输入宿主的输入框（光标）附近；找不到宿主时回落工作区居中。
  PlaceWindowNearAnchor(w, h);
  RebuildRegion();
  // 建窗前记一次前台：随后的 SetForegroundWindow 会把前台换成自己。
  NoteExternalForeground(GetForegroundWindow());
  ShowWindow(hwnd_, SW_SHOW);
  UpdateWindow(hwnd_);
  const ULONGLONG t_paint = GetTickCount64();
  SetForegroundWindow(hwnd_);
  FocusList();  // 同上：默认焦点落在短语列表
  if (g_self == nullptr) g_self = this;
  // 之后用户点进任何外部窗口，WinEvent 都会把宿主更新成最新的那个。
  if (fg_hook_ == nullptr) {
    fg_hook_ = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, nullptr,
                               &ManagerWindow::OnForegroundEvent, 0, 0,
                               WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
  }
  // M5 归因日志：面板创建三段耗时（窗体构建含列表 / 首绘 / 合计）。
  LogToApp(logging::Level::kInfo,
           Tr(L"[perf] panel_create_ms=") + std::to_wstring(t_paint - t_show0) +
           Tr(L" win_create_ms=") + std::to_wstring(t_win - t_show0) +
           Tr(L" first_paint_ms=") + std::to_wstring(t_paint - t_win));
  return true;
}

// M3：Alt+. / 托盘双击的开关语义——可见且在前台 ⇒ 隐藏（退到托盘）；否则唤起。
bool ManagerWindow::ToggleVisible(HINSTANCE instance, std::wstring* error) {
  if (hwnd_ != nullptr && IsWindowVisible(hwnd_) && IsForegroundOf(hwnd_)) {
    ShowWindow(hwnd_, SW_HIDE);
    return true;
  }
  return Show(instance, error);
}

// M3 收窄批：弹窗锚点 = 输入宿主里输入框的光标位置。
// 优先用 GetGUIThreadInfo 的 rcCaret（真光标）；拿不到就退回焦点控件矩形的下沿。
bool ManagerWindow::ComputeAnchorPoint(POINT* out) const {
  if (out == nullptr) return false;
  HWND host = ResolveHostWindow();
  if (host == nullptr || !IsWindow(host)) host = GetForegroundWindow();
  if (host == nullptr || !IsWindow(host)) return false;
  if (IsOwnProcessWindow(host)) return false;  // 自己的窗口不是宿主
  DWORD pid = 0;
  const DWORD thread = GetWindowThreadProcessId(host, &pid);
  if (thread == 0) return false;
  GUITHREADINFO gti{};
  gti.cbSize = sizeof(gti);
  if (!GetGUIThreadInfo(thread, &gti)) return false;
  HWND focus = gti.hwndFocus;
  if (focus == nullptr || !IsWindow(focus)) focus = gti.hwndActive;
  if (focus == nullptr || !IsWindow(focus)) focus = host;
  POINT pt{};
  const RECT& caret = gti.rcCaret;
  if (caret.right > caret.left && caret.bottom > caret.top) {
    // rcCaret 是焦点控件的客户区坐标。
    pt.x = caret.left;
    pt.y = caret.bottom;
    if (!ClientToScreen(focus, &pt)) return false;
  } else {
    RECT fr{};
    if (!GetWindowRect(focus, &fr)) return false;
    pt.x = fr.left;
    pt.y = fr.bottom;
  }
  *out = pt;
  return true;
}

// 把窗口贴到锚点下方（放不下就翻到光标上方），最后夹回工作区，避免跑到屏幕外。
void ManagerWindow::PlaceWindowNearAnchor(int w, int h) {
  if (hwnd_ == nullptr) return;
  POINT anchor{};
  const bool anchored = ComputeAnchorPoint(&anchor);
  RECT wa{};
  bool have_work = false;
  if (anchored) {
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    const HMONITOR mon = MonitorFromPoint(anchor, MONITOR_DEFAULTTONEAREST);
    if (mon != nullptr && GetMonitorInfoW(mon, &mi)) {
      wa = mi.rcWork;
      have_work = true;
    }
  }
  if (!have_work) {
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    if (wa.right <= wa.left || wa.bottom <= wa.top) wa = RECT{0, 0, 1920, 1080};
  }
  int x = 0;
  int y = 0;
  if (anchored) {
    const int gap = Scale(8, dpi_);
    x = anchor.x;
    y = anchor.y + gap;
    if (y + h > wa.bottom) y = anchor.y - gap - h;  // 下方放不下：翻到光标上方
  } else {
    x = wa.left + ((wa.right - wa.left) - w) / 2;
    y = wa.top + ((wa.bottom - wa.top) - h) / 2;
  }
  if (x + w > wa.right) x = wa.right - w;
  if (y + h > wa.bottom) y = wa.bottom - h;
  if (x < wa.left) x = wa.left;
  if (y < wa.top) y = wa.top;
  SetWindowPos(hwnd_, nullptr, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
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

bool ManagerWindow::WaitForInputFocus(HWND host, int timeout_ms) {
  if (host == nullptr) return false;
  const ULONGLONG deadline = GetTickCount64() + static_cast<ULONGLONG>(timeout_ms);
  for (;;) {
    DWORD pid = 0;
    const DWORD thread = GetWindowThreadProcessId(host, &pid);
    if (thread != 0) {
      GUITHREADINFO gti{};
      gti.cbSize = sizeof(gti);
      if (GetGUIThreadInfo(thread, &gti)) {
        HWND focus = gti.hwndFocus;
        // 焦点落回宿主的子控件（输入框）才算就绪。焦点还停在宿主窗体本身时，
        // 注入的 Ctrl+V 会被窗体吃掉，粘贴内容丢失（实测：宿主输入框文本为空）。
        if (focus != nullptr && focus != host && IsChild(host, focus)) return true;
      }
    }
    if (GetTickCount64() >= deadline) return false;
    Sleep(5);
  }
}

bool ManagerWindow::DeliverText(const std::wstring& text) {
  if (hwnd_ == nullptr || text.empty()) return false;
  HWND host = ResolveHostWindow();
  if (host == nullptr) {
    if (status_ != nullptr) {
      SetStatusText(status_, Tr(L"上屏失败：没有记录到宿主窗口，请先点一下要输入的输入框再打开 FluxPhrase"));
    }
    return false;
  }

  // §21.19 实测（两轮红样本）：切前台这一步失败时前台窗口变成 NULL，激活请求被系统
  // 挂起 600ms 也不生效。红样本的共同特征是「双击的最后一个 WM_LBUTTONUP 还没被本线程
  // 派发」——此时本线程输入队列的 QS_LBUTTON 还置位，系统不接受「把前台交给别的进程」。
  // ⇒ 请求激活之前必须先了结手势（泵消息，把挂起的 UP 派发掉）。
  SettleMouseGesture(200, 0);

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
    if (status_ != nullptr) SetStatusText(status_, Tr(L"上屏失败：没能把焦点交还给原窗口"));
    return false;
  }
  // 复核：等待期间用户可能已把焦点挪到别的窗口。此时既不该隐藏自己（会被当成崩溃），
  // 更不能注入——SendTextToForeground 打的是「当前前台」，盲打会把内容写进别人窗口。
  if (!IsForegroundOf(host)) {
    if (status_ != nullptr) SetStatusText(status_, Tr(L"上屏失败：焦点已切到其他窗口，已取消"));
    return false;
  }
  ShowWindow(hwnd_, SW_HIDE);  // 自动关闭：常驻托盘，只隐藏不销毁（与 WM_CLOSE 同语义）
  // 隐藏前台窗口可能让前台短暂变成 0 或别人：注入前再确认一次，否则内容会打到任意窗口。
  if (!WaitForForeground(host, 120)) {
    ShowWindow(hwnd_, SW_SHOW);
    SetForegroundWindow(hwnd_);
    if (status_ != nullptr) SetStatusText(status_, Tr(L"上屏失败：隐藏后焦点未能交还给原窗口"));
    return false;
  }
  // 宿主重新拿到前台后，它把焦点交还给输入框是异步的（WM_ACTIVATE 在宿主线程里排队处理）。
  // 焦点还停在宿主窗体本身时就注入 Ctrl+V，按键会被窗体吃掉 ⇒ 粘贴内容丢失
  // （实测：宿主输入框文本为空，但随后焦点确实回到了输入框，说明按键没进输入框）。
  // 这里最多等 250ms 让宿主的输入焦点落回子控件；等不到（宿主没有子级输入框、
  // 或焦点由宿主自行管理）就按旧行为直接注入，不改变既有语义。
  WaitForInputFocus(host, 250);
  const SendResult result = SendTextToForeground(text, inject_mode_, sendinput_delay_ms_);
  if (!result.ok) {
    ShowWindow(hwnd_, SW_SHOW);
    SetForegroundWindow(hwnd_);
    if (status_ != nullptr) {
      SetStatusText(status_,
                    result.message.empty() ? Tr(L"上屏失败：无法写入宿主窗口") : result.message);
    }
    return false;
  }
  // 降级（剪贴板非文本 / 提权窗口 / 粘贴失败）也给用户一句说明，别静默换通道。
  if (!result.message.empty() && status_ != nullptr) SetStatusText(status_, result.message);
  return true;
}

bool ManagerWindow::ActivatePhraseAt(int row) {
  if (session_ == nullptr || list_ == nullptr || row < 0) return false;
  const auto& rows = session_->visible();
  if (static_cast<size_t>(row) >= rows.size()) return false;
  const phrasecore::Phrase* phrase = rows[row];
  if (phrase == nullptr || phrase->content.empty()) {
    if (status_ != nullptr) SetStatusText(status_, Tr(L"这条短语没有可以上屏的内容"));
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
      CreateChildren(hwnd);
      ApplyFont();
      RefreshTree();
      RefreshList();
      RefreshEmptyState();
      RefreshStatus();
      Layout();
      return 0;

    case WM_SIZE:
      Layout();
      shadow_.Sync();
      return 0;

    case WM_MOVE:
      shadow_.Sync();
      return 0;

    case WM_SHOWWINDOW:
      shadow_.OnShow(wp != 0);
      if (wp == 0) PostMessageW(hwnd, kMsgTrimIdle, 0, 0);  // 隐藏即进入后台静默态：延迟收缩工作集
      return 0;

    case kMsgTrimIdle:
      TrimWorkingSetToIdle();
      return 0;

    // M3c Task 4：延迟建阴影。首帧不能在 WM_SHOWWINDOW 里同步算（会阻塞 ShowWindow ~100ms，
    // 把「已创建未显示」的窗口期拉长 ⇒ 装机判据采到那一瞬会假红）。这里在消息循环里回调。
    case fluxshadow::kShadowSyncMessage:
      shadow_.Sync(true);
      return 0;

    case kDpiChangedMessage: {
      const int new_dpi = static_cast<int>(HIWORD(wp));
      if (new_dpi > 0) dpi_ = new_dpi;
      ApplyFont();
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
      SetTextColor(dc, fluxui::kTextSecondary);
      return reinterpret_cast<LRESULT>(bg_brush_);
    }

    case WM_CTLCOLOREDIT: {
      // M3 搜索框：搜索底色 + 主文字色（圆角背景由控件自身 region 裁剪）。
      if (reinterpret_cast<HWND>(lp) == search_) {
        HDC dc = reinterpret_cast<HDC>(wp);
        SetTextColor(dc, fluxui::kTextPrimary);
        SetBkColor(dc, fluxui::kSearchBg);
        return reinterpret_cast<LRESULT>(search_bg_brush_);
      }
      break;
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
        case kCmdImport:
          ImportLibrary(hwnd_);
          return 0;
        case kCmdExport:
          ExportLibrary(hwnd_);
          return 0;
        case kCmdAbout:
          ShowAbout();
          return 0;
        case kCmdSettings:
          if (on_open_settings_) on_open_settings_();
          return 0;
        default:
          break;
      }
      return 0;
    }

    case kMsgDeliverRow: {
      // 双击已从 comctl32 的鼠标帧解耦到这里：栈上不再有 comctl32 帧。
      // 等鼠标手势彻底了结（§21.19）：双击序列的最后一个 WM_LBUTTONUP 只要还没被
      // 本线程派发，队列里就还挂着它，向别的进程请求激活会被系统挂起（前台短暂为
      // NULL）⇒ 上屏在切前台那步失败。这里泵消息直到队列不再挂 WM_LBUTTONUP，
      // 并留 30ms 缓冲给系统输入线程；这一帧残留的重绘/悬停消息也随泵一并派发干净。
      // 排查崩溃期加的「等物理键松开 + 排空残留消息」两道保险已撤：§21.16 定性那轮
      // 崩溃是验收脚本自伤、产品侧无缺陷，手势了结统一由 SettleMouseGesture 负责。
      SettleMouseGesture(300, 30);
      ActivatePhraseAt(static_cast<int>(wp));
      return 0;
    }

    case WM_NOTIFY: {
      auto* hdr = reinterpret_cast<NMHDR*>(lp);
      if (hdr == nullptr) return 0;
      if (hdr->hwndFrom == list_ && hdr->code == LVN_GETDISPINFOW && UseGetDispInfo()) {
        // M5 第一棒 A：LVS_OWNERDATA 虚拟列表——控件不存文本/lParam，按行号向 session_->visible() 取。
        auto* di = reinterpret_cast<NMLVDISPINFOW*>(lp);
        const int row = di->item.iItem;
        const phrasecore::Phrase* p = nullptr;
        if (session_ != nullptr && row >= 0) {
          const auto& rows = session_->visible();
          if (static_cast<size_t>(row) < rows.size()) p = rows[row];
        }
        if ((di->item.mask & LVIF_TEXT) != 0 && di->item.pszText != nullptr &&
            di->item.cchTextMax > 0) {
          const wchar_t* src = (p != nullptr) ? p->content.c_str() : L"";
          wcsncpy_s(di->item.pszText, di->item.cchTextMax, src, _TRUNCATE);
        }
        if ((di->item.mask & LVIF_PARAM) != 0) {
          di->item.lParam = (p != nullptr) ? static_cast<LPARAM>(p->id) : 0;
        }
        return 0;
      }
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
      // M3：树自绘（选中蓝底白字 + 右对齐计数）。普通窗口过程直接返回 CDRF 值
      // （DWLP_MSGRESULT 机制只适用于 DefDlgProc 对话框，本窗口类无 cbWndExtra）。
      if (hdr->hwndFrom == tree_ && hdr->code == NM_CUSTOMDRAW) {
        return TreeCustomDraw(reinterpret_cast<NMTVCUSTOMDRAW*>(lp));
      }
      // M3：右键菜单替代菜单栏。先选中命中节点/行，再在屏幕坐标弹菜单。
      if (hdr->hwndFrom == tree_ && hdr->code == NM_RCLICK) {
        POINT pt{};
        GetCursorPos(&pt);
        POINT client = pt;
        ScreenToClient(tree_, &client);
        TVHITTESTINFO ht{};
        ht.pt = client;
        const HTREEITEM hit = TreeView_HitTest(tree_, &ht);
        if (hit != nullptr) TreeView_SelectItem(tree_, hit);
        ShowTreeContextMenu(pt);
        return 0;
      }
      if (hdr->hwndFrom == list_ && hdr->code == NM_RCLICK) {
        auto* nmia = reinterpret_cast<LPNMITEMACTIVATE>(lp);
        if (nmia != nullptr && nmia->iItem >= 0) {
          ListView_SetItemState(list_, nmia->iItem, LVIS_SELECTED | LVIS_FOCUSED,
                                LVIS_SELECTED | LVIS_FOCUSED);
        }
        POINT pt{};
        GetCursorPos(&pt);
        ShowListContextMenu(pt);
        return 0;
      }
      return 0;
    }

    // M3：toolbar 空白可拖动（WS_POPUP 无标题栏，HTCAPTION 交系统处理移动）。
    case WM_NCHITTEST: {
      const LRESULT hit = DefWindowProcW(hwnd, msg, wp, lp);
      POINT pt = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
      ScreenToClient(hwnd, &pt);
      const RECT toolbar = {layout_.toolbar.left, layout_.toolbar.top, layout_.toolbar.right,
                            layout_.toolbar.bottom};
      if (PtInRect(&toolbar, pt) && ChildWindowFromPoint(hwnd, pt) == hwnd) {
        return HTCAPTION;
      }
      return hit;
    }

    // M3：ownerdraw 列表行高。
    case WM_MEASUREITEM: {
      auto* mis = reinterpret_cast<MEASUREITEMSTRUCT*>(lp);
      if (mis != nullptr && mis->CtlType == ODT_LISTVIEW) {
        mis->itemHeight = static_cast<UINT>(fluxmanager::MetricsForDpi(dpi_).list_row_height);
        return TRUE;
      }
      break;
    }

    // M3：ownerdraw 列表行 / 工具栏按钮。
    case WM_DRAWITEM: {
      auto* dis = reinterpret_cast<DRAWITEMSTRUCT*>(lp);
      if (dis != nullptr && dis->CtlType == ODT_LISTVIEW) {
        DrawListItem(dis);
        return TRUE;
      }
      if (dis != nullptr && dis->CtlType == ODT_BUTTON) {
        DrawButton(dis);
        return TRUE;
      }
      break;
    }

    // M3：父窗 chrome（背景/侧栏/分隔线/底栏）。
    case WM_TIMER:
      // 分类切换滑动指示器的动画帧（16ms 一帧，只重画侧栏左缘那条槽）。
      if (wp == kIndicatorTimerId) {
        AnimateIndicator();
        return 0;
      }
      break;

    case WM_PAINT: {
      PAINTSTRUCT ps{};
      HDC dc = BeginPaint(hwnd, &ps);
      PaintChrome(hwnd, dc);
      EndPaint(hwnd, &ps);
      LogWs(L"paint");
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

    // 焦点兜底：无边框窗口刚显示 / 用户点了空白处时，焦点停在主窗口本身，
    // 键盘消息只到这里。把焦点交回列表，方向键与 Enter 才有意义。
    case WM_SETFOCUS: {
      HWND focus = GetFocus();
      if (focus != list_ && focus != tree_ && focus != search_ && focus != settings_btn_ &&
          focus != new_btn_ && focus != add_category_btn_) {
        FocusList();
      }
      return 0;
    }

    // 主窗口自身的键盘兜底（焦点在列表/树时由各自子类化过程先处理）。
    case WM_KEYDOWN:
      switch (wp) {
        case VK_ESCAPE:
          ShowWindow(hwnd, SW_HIDE);  // 与 WM_CLOSE 一致：收起而不是退出
          return 0;
        case VK_RETURN:
          if (SendSelectedPhrase()) return 0;
          break;
        case VK_UP:
        case VK_DOWN:
          FocusList();
          PostMessageW(list_, WM_KEYDOWN, wp, lp);
          return 0;
        case VK_RIGHT:
          FocusList();
          return 0;
        case VK_LEFT:
          FocusTree();
          return 0;
        case VK_DELETE:
          SendMessageW(hwnd, WM_COMMAND, MAKEWPARAM(kCmdPhraseDelete, 0), 0);
          return 0;
        default:
          break;
      }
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
      shadow_.Destroy();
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

void ManagerWindow::CreateChildren(HWND hwnd) {
  const auto inst =
      reinterpret_cast<HINSTANCE>(GetWindowLongPtrW(hwnd, GWLP_HINSTANCE));
  const auto id = [](int value) {
    return reinterpret_cast<HMENU>(static_cast<INT_PTR>(value));
  };

  // M3：搜索框平铺无边框；左边距给放大镜留位，圆角 region 在 Layout() 里随尺寸设置。
  // M4：改用多行 EDIT。单行 EDIT 不处理 EM_SETRECT（微软文档：该消息只被多行编辑框处理），
  // 排版矩形（左边距 + 垂直位置）只有多行 EDIT 才能精确控制。
  // 代价：回车会插入换行 ⇒ SearchSubclassProc 拦掉；超宽文本由排版矩形裁剪（不换行）。
  search_ = CreateWindowExW(0, L"EDIT", L"",
                            WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_MULTILINE, 0, 0, 0, 0, hwnd,
                            id(kIdSearch), inst, nullptr);
  if (search_ != nullptr) {
    SendMessageW(search_, EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(Tr(L"搜索短语")));
    UpdateSearchTextMetrics();
    search_proc_ = reinterpret_cast<WNDPROC>(
        SetWindowLongPtrW(search_, GWLP_WNDPROC,
                          reinterpret_cast<LONG_PTR>(&ManagerWindow::SearchSubclassProc)));
  }

  // M3：工具栏右侧 设置(齿轮 1401) / 新建(蓝底白字 1101)，均 ownerdraw。
  settings_btn_ = CreateWindowExW(0, L"BUTTON", L"", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 0, 0, 0,
                                  0, hwnd, id(kCmdSettings), inst, nullptr);
  new_btn_ = CreateWindowExW(0, L"BUTTON", L"", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 0, 0, 0, 0,
                             hwnd, id(1101), inst, nullptr);
  if (settings_btn_ != nullptr) {
    // 两个按钮同为 BUTTON 类，原过程一致：button_proc_ 只存一份，new_btn_ 复用。
    button_proc_ = reinterpret_cast<WNDPROC>(
        SetWindowLongPtrW(settings_btn_, GWLP_WNDPROC,
                          reinterpret_cast<LONG_PTR>(&ManagerWindow::ButtonSubclassProc)));
    if (new_btn_ != nullptr) {
      SetWindowLongPtrW(new_btn_, GWLP_WNDPROC,
                        reinterpret_cast<LONG_PTR>(&ManagerWindow::ButtonSubclassProc));
    }
  }

  // 侧栏「分类」头右端的「+」：复用右键菜单「新建分类」（1201）的命令路径，不新增语义。
  // 头行由父窗自绘，但「+」必须是真控件才可点；无 WS_TABSTOP，不进 Tab 环。
  add_category_btn_ = CreateWindowExW(0, L"BUTTON", L"", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
                                      0, 0, 0, 0, hwnd, id(kCmdCategoryNew), inst, nullptr);
  if (add_category_btn_ != nullptr && button_proc_ != nullptr) {
    SetWindowLongPtrW(add_category_btn_, GWLP_WNDPROC,
                      reinterpret_cast<LONG_PTR>(&ManagerWindow::ButtonSubclassProc));
  }

  tree_ = CreateWindowExW(0, WC_TREEVIEWW, L"",
                          WS_CHILD | WS_VISIBLE | WS_TABSTOP | TVS_HASBUTTONS | TVS_SHOWSELALWAYS |
                              TVS_FULLROWSELECT,
                          0, 0, 0, 0, hwnd, id(kIdTree), inst, nullptr);
  if (tree_ != nullptr) {
    SendMessageW(tree_, TVM_SETBKCOLOR, 0, static_cast<LPARAM>(fluxui::kSidebarBg));
    SendMessageW(tree_, TVM_SETITEMHEIGHT, Scale(30, dpi_), 0);
    // Task 19：整行选中（TVS_FULLROWSELECT）让右对齐计数落在强调色底上、不再白字压浅底；
    //          每层缩进收到 14，嵌套分类不右漂。文字左起由 PaintChrome 动态量取后对齐「分类」头。
    SendMessageW(tree_, TVM_SETINDENT, 0, static_cast<LPARAM>(Scale(14, dpi_)));
    // 分类拖拽插入线用原生 TVM_SETINSERTMARK 绘制，颜色取强调色（默认系统色在浅底上偏淡）。
    SendMessageW(tree_, TVM_SETINSERTMARKCOLOR, 0, static_cast<LPARAM>(fluxui::kAccent));
  }

  // M5 二分开关：虚拟列表（LVS_OWNERDATA）可关，回到 da43774 之前的逐行 InsertItem 路径。
  DWORD list_style = WS_CHILD | WS_VISIBLE | WS_TABSTOP | LVS_REPORT | LVS_NOCOLUMNHEADER |
                     LVS_OWNERDRAWFIXED | LVS_SHOWSELALWAYS | LVS_SINGLESEL;
  if (UseVirtualList()) list_style |= LVS_OWNERDATA;
  list_ = CreateWindowExW(0, WC_LISTVIEWW, L"", list_style, 0, 0, 0, 0, hwnd, id(kIdList), inst,
                          nullptr);
  // M5 二分实验锚点：把生效的列表模式打进 app 日志，证明开关真的生效（避免"没跑到的绿灯"）。
  LogToApp(logging::Level::kInfo,
           Tr(L"[perf] list_mode=") + std::wstring(UseVirtualList() ? L"virtual" : L"legacy") +
               Tr(L" getdisp=") + std::wstring(UseGetDispInfo() ? L"on" : L"off"));
  if (list_ != nullptr) {
    ListView_SetExtendedListViewStyle(list_, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);
    // M3：单列全宽（Layout 时 SetColumnWidth），行内容由 DrawListItem 自绘。
    LVCOLUMNW col{};
    col.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_SUBITEM;
    col.pszText = const_cast<LPWSTR>(Tr(L"短语"));
    col.cx = Scale(420, dpi_);
    col.iSubItem = 0;
    ListView_InsertColumn(list_, 0, &col);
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
    SetWindowTextW(empty_, Tr(L"暂无短语：点右上角『新建』添加，或用右键菜单导入。"));
  }

  // M3：2005 改隐藏 STATIC；文本经 SetStatusText 写入，底栏由父窗 PaintChrome 绘制。
  status_ = CreateWindowExW(0, L"STATIC", L"", WS_CHILD, 0, 0, 0, 0, hwnd, id(kIdStatus), inst,
                            nullptr);
}

// 1.6.2：树项文字左侧内距。用户反复反馈「文本与蓝色胶囊左缘过近」——根因是 1.5.0 起
// 每轮只改 Layout.cpp 的 inset_l（挪动整棵 SysTreeView32），而文字和选中胶囊都在树控件
// 客户区内、随控件一起右移，二者之间的内距始终是原生控件的固定值（168dpi 实测约 7px）。
// 这里给树挂一张全透明占位图列表：原生控件为带图项预留「图宽 + 间距」，文字随之右移；
// 全行选中胶囊仍从控件左缘起画 ⇒ 胶囊左缘到文字的间距真正加大。
void ManagerWindow::ApplyTreeTextPad() {
  if (tree_ == nullptr) return;
  const int want_w = Scale(10, dpi_);
  const int want_h = Scale(16, dpi_);
  if (tree_pad_images_ != nullptr && tree_pad_w_ == want_w && tree_pad_h_ == want_h) return;
  HIMAGELIST fresh = ImageList_Create(want_w, want_h, ILC_COLOR24 | ILC_MASK, 1, 0);
  if (fresh == nullptr) return;
  // 颜色位图（内容随意）+ 全白单色掩码（掩码位 1 = 透明）⇒ 占位图完全透明。
  HBITMAP color = CreateBitmap(want_w, want_h, 1, 24, nullptr);
  std::vector<BYTE> mask_bits(static_cast<size_t>((want_w + 15) / 16) * 2 * want_h, 0xFF);
  HBITMAP mask = CreateBitmap(want_w, want_h, 1, 1, mask_bits.data());
  if (color == nullptr || mask == nullptr) {
    if (color != nullptr) DeleteObject(color);
    if (mask != nullptr) DeleteObject(mask);
    ImageList_Destroy(fresh);
    return;
  }
  ImageList_Add(fresh, color, mask);
  DeleteObject(color);
  DeleteObject(mask);
  HIMAGELIST old = tree_pad_images_;
  TreeView_SetImageList(tree_, fresh, TVSIL_NORMAL);  // 先换新列表，再销毁旧的
  tree_pad_images_ = fresh;
  tree_pad_w_ = want_w;
  tree_pad_h_ = want_h;
  if (old != nullptr) ImageList_Destroy(old);
}

void ManagerWindow::ApplyFont() {
  // 先建新再删旧，避免控件短暂持有悬空字体。
  HFONT fresh = CreateUiFont(dpi_);
  if (fresh != nullptr) {
    if (font_ != nullptr) DeleteObject(font_);
    font_ = fresh;
  }
  HFONT* extras[] = {&list_text_font_, &meta_font_, &button_font_, &sidebar_header_font_,
                     &search_icon_font_, &gear_icon_font_, &plus_icon_font_};
  for (HFONT* slot : extras) {
    if (*slot != nullptr) {
      DeleteObject(*slot);
      *slot = nullptr;
    }
  }
  list_text_font_ = fluxui::MakeFont(dpi_, 14);
  meta_font_ = fluxui::MakeFont(dpi_, 11);
  button_font_ = fluxui::MakeFont(dpi_, 13, FW_SEMIBOLD);
  sidebar_header_font_ = fluxui::MakeFont(dpi_, 11, FW_SEMIBOLD);
  search_icon_font_ = fluxui::MakeFont(dpi_, 14, FW_NORMAL, L"Segoe MDL2 Assets");
  gear_icon_font_ = fluxui::MakeFont(dpi_, 16, FW_NORMAL, L"Segoe MDL2 Assets");
  plus_icon_font_ = fluxui::MakeFont(dpi_, 12, FW_NORMAL, L"Segoe MDL2 Assets");
  // list 为 ownerdraw（DrawListItem 内自选字体）；status 隐藏不画。
  HWND kids[] = {search_, tree_, empty_};
  for (HWND kid : kids) {
    if (kid != nullptr) SendMessageW(kid, WM_SETFONT, reinterpret_cast<WPARAM>(font_), TRUE);
  }
  UpdateSearchTextMetrics();
  ApplyTreeTextPad();
}

// 搜索框是多行 EDIT：排版矩形（formatting rectangle）决定文字绘制区域，
// 只有多行 EDIT 才会处理 EM_SETRECT（微软文档：该消息只被多行编辑框处理）。
// left = 放大镜图标宽 + 呼吸位 ⇒ 左侧文字边距；top = (高 - 字体行高)/2 ⇒ 垂直居中。
// right 远大于客户区宽度 ⇒ 长文本不折行（折行位置由排版矩形决定）。
void ManagerWindow::UpdateSearchTextMetrics() {
  if (search_ == nullptr) return;
  RECT client{};
  if (!GetClientRect(search_, &client)) return;
  const int width = client.right - client.left;
  const int height = client.bottom - client.top;
  if (width <= 0 || height <= 0) return;
  HDC dc = GetDC(search_);
  if (dc == nullptr) return;
  HFONT font = reinterpret_cast<HFONT>(SendMessageW(search_, WM_GETFONT, 0, 0));
  HGDIOBJ old_font = font != nullptr ? SelectObject(dc, font) : nullptr;
  TEXTMETRICW tm{};
  const bool measured = GetTextMetricsW(dc, &tm) != FALSE;
  if (old_font != nullptr) SelectObject(dc, old_font);
  ReleaseDC(search_, dc);
  if (!measured || tm.tmHeight <= 0) return;
  const int top = (height - tm.tmHeight) / 2;
  // 左边距：放大镜图标占 10~24px，文字从 34px 起（图标 + 呼吸位）。
  // right 远大于客户区宽度：折行位置由排版矩形决定，right 够大就不会折行。
  const int left = Scale(34, dpi_);
  RECT text_rect{left, top, width + 2048, top + tm.tmHeight};
  // wParam 必须为 0（普通编辑框按绝对坐标处理 lParam 的 RECT）。
  SendMessageW(search_, EM_SETRECT, 0, reinterpret_cast<LPARAM>(&text_rect));
}

void ManagerWindow::Layout() {
  if (hwnd_ == nullptr) return;
  RECT rc{};
  if (!GetClientRect(hwnd_, &rc)) return;
  const fluxmanager::UiMetrics metrics = fluxmanager::MetricsForDpi(dpi_);
  layout_ = fluxmanager::ComputeLayout(rc.right - rc.left, rc.bottom - rc.top, metrics);
  const auto place = [](HWND kid, const fluxmanager::UiRect& r) {
    if (kid == nullptr) return;
    MoveWindow(kid, r.left, r.top, r.width(), r.height(), TRUE);
  };
  place(search_, layout_.search);
  place(settings_btn_, layout_.settings_button);
  place(new_btn_, layout_.new_button);
  place(add_category_btn_, layout_.sidebar_add);
  place(tree_, layout_.tree);
  place(list_, layout_.list);
  place(empty_, layout_.empty_label);
  place(status_, layout_.status);
  if (list_ != nullptr) ListView_SetColumnWidth(list_, 0, layout_.list.width());
  // 搜索框圆角 region（MoveWindow 之后设置；region 交窗口所有，勿 DeleteObject）。
  // M5：几何没变就不重设（固定分配就地复用）；FLUXPHRASE_NO_REGION=1 完全不设（对照组）。
  if (search_ != nullptr && !EnvSwitchOff(L"FLUXPHRASE_NO_REGION")) {
    const int sw = layout_.search.width();
    const int sh = layout_.search.height();
    if (sw != search_region_w_ || sh != search_region_h_) {
      HRGN rgn = CreateRoundRectRgn(0, 0, sw + 1, sh + 1, Scale(8, dpi_) * 2, Scale(8, dpi_) * 2);
      if (rgn != nullptr) {
        SetWindowRgn(search_, rgn, TRUE);
        search_region_w_ = sw;
        search_region_h_ = sh;
      }
    }
  }
  RebuildRegion();
  // 窗口尺寸变了：选中行在树里的位置也变了，指示器重新落位。
  UpdateIndicator(false);
  InvalidateRect(hwnd_, nullptr, FALSE);
}

void ManagerWindow::RebuildRegion() {
  if (hwnd_ == nullptr) return;
  if (EnvSwitchOff(L"FLUXPHRASE_NO_REGION")) return;  // M5 对照开关
  RECT rc{};
  if (!GetClientRect(hwnd_, &rc)) return;
  const int radius = Scale(12, dpi_) * 2;  // CreateRoundRectRgn 用椭圆直径口径
  // M5 固定分配就地复用：几何没变就不重建。SetWindowRgn 每次换一个新的 region，
  // 窗口形状变化会让系统重新生成整窗大小的裁剪/合成数据；重复设置没有任何收益。
  if (rc.right == region_w_ && rc.bottom == region_h_ && radius == region_radius_) return;
  HRGN rgn = CreateRoundRectRgn(0, 0, rc.right + 1, rc.bottom + 1, radius, radius);
  if (rgn != nullptr) {
    SetWindowRgn(hwnd_, rgn, TRUE);
    region_w_ = rc.right;
    region_h_ = rc.bottom;
    region_radius_ = radius;
    LogWs(L"region_set");
  }
}

void ManagerWindow::PaintChrome(HWND hwnd, HDC dc) {
  RECT client{};
  GetClientRect(hwnd, &client);
  const fluxmanager::UiMetrics metrics = fluxmanager::MetricsForDpi(dpi_);
  HBRUSH bg = CreateSolidBrush(fluxui::kWindowBg);
  FillRect(dc, &client, bg);
  DeleteObject(bg);
  // 侧栏底 + 右缘线（UiRect 非 RECT，显式构造）。
  const RECT side = {layout_.sidebar.left, layout_.sidebar.top, layout_.sidebar.right,
                     layout_.sidebar.bottom};
  HBRUSH sb = CreateSolidBrush(fluxui::kSidebarBg);
  FillRect(dc, &side, sb);
  DeleteObject(sb);
  fluxui::DrawLine(dc, side.right - 1, side.top, side.right - 1, side.bottom, fluxui::kSidebarEdge);
  // 分类切换滑动指示器：侧栏左缘留白槽（sidebar.left → tree.left）里的一颗强调色胶囊。
  // 父窗自绘 ⇒ 画在侧栏底色上；树是子窗、只覆盖 tree.left 右侧 ⇒ 这条槽不会被遮住。
  if (indicator_y_ >= 0 && indicator_h_ > 0) {
    const int pill_w = Scale(4, dpi_);
    // 1.6.0：胶囊紧贴树的左缘，不再孤零零贴在窗口最左缘 —— 侧栏左缘留白加宽到
    // 20px 后，贴在 x=3 的滑块会与文字脱节（滑块标记的是那一行，得贴着那一行）。
    int pill_x = layout_.tree.left - Scale(8, dpi_);
    if (pill_x < layout_.sidebar.left + Scale(2, dpi_)) {
      pill_x = layout_.sidebar.left + Scale(2, dpi_);
    }
    const int pill_inset = Scale(4, dpi_);
    RECT pill{pill_x, indicator_y_ + pill_inset, pill_x + pill_w,
               indicator_y_ + indicator_h_ - pill_inset};
    if (pill.bottom > pill.top) {
      fluxui::FillRoundRect(dc, pill, Scale(2, dpi_), fluxui::kAccent);
    }
  }
  // 侧栏头「分类」标题已按用户要求移除（2026-12-07）：分类树直接从侧栏顶部开始显示，
  // 新建分类的「+」改到侧栏右下角（见 Layout.cpp sidebar_add）。
  // toolbar 下边线。
  fluxui::DrawLine(dc, 0, layout_.toolbar.bottom - 1, client.right, layout_.toolbar.bottom - 1,
                   fluxui::kDivider);
  // 左上角品牌标识：exe 内嵌图标（与托盘同源），20 逻辑像素、左缘 = toolbar_padding、
  // 在 toolbar 内垂直居中；与 Layout.cpp 里搜索框让位的品牌占位同源，改一处必须同步改另一处。
  // HICON 按像素尺寸缓存：只有 DPI 变化才重建，避免每帧 LoadImage 抖动句柄。
  const int brand_px = Scale(20, dpi_);
  static HICON brand_icon = nullptr;
  static int brand_icon_px = 0;
  if (brand_icon_px != brand_px) {
    if (brand_icon != nullptr) DestroyIcon(brand_icon);
    brand_icon = static_cast<HICON>(
        LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(fluxphrase::tray::kAppIconResourceId),
                   IMAGE_ICON, brand_px, brand_px, LR_DEFAULTCOLOR));
    brand_icon_px = brand_px;
  }
  if (brand_icon != nullptr) {
    DrawIconEx(dc, metrics.toolbar_padding, (layout_.toolbar.bottom - brand_px) / 2, brand_icon,
               brand_px, brand_px, 0, nullptr, DI_NORMAL);
  }
  // 底栏：左快捷键提示 + 右状态文本（2005 隐藏 STATIC）。
  const RECT bottom = {layout_.status.left, layout_.status.top, layout_.status.right,
                       layout_.status.bottom};
  fluxui::DrawLine(dc, 0, bottom.top, client.right, bottom.top, fluxui::kDivider);
  const int bp = metrics.bottom_padding;
  HGDIOBJ of = SelectObject(dc, meta_font_);
  SetTextColor(dc, fluxui::kTextSecondary);
  // 版本号固定贴右下角（本阶段只展示；后续点它做在线升级）。
  const std::wstring version_text = std::wstring(L"v") + fluxmanager::kVersion;
  RECT measure{0, 0, 0, 0};
  DrawTextW(dc, version_text.c_str(), -1, &measure, DT_SINGLELINE | DT_NOPREFIX | DT_CALCRECT);
  const int version_w = measure.right - measure.left;
  RECT vrc = {client.right - bp - version_w, bottom.top, client.right - bp, bottom.bottom};
  DrawTextW(dc, version_text.c_str(), -1, &vrc,
            DT_SINGLELINE | DT_VCENTER | DT_RIGHT | DT_NOPREFIX);
  // 提示与状态分享版本号左侧的空间：3/4 处切分，两端都省略收尾。
  const int tail_right = std::max(bp, static_cast<int>(vrc.left) - Scale(12, dpi_));
  const int split = bp + (tail_right - bp) * 3 / 4;
  RECT hint = {bp, bottom.top, std::max(bp, split - Scale(8, dpi_)), bottom.bottom};
  const std::wstring hint_text =
      Tr(L"↑↓ 选择 · Enter 上屏 · Esc 收起 · ") + hotkey_text_ + Tr(L" 唤起/隐藏");
  DrawTextW(dc, hint_text.c_str(), -1, &hint,
            DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
  wchar_t status_text[512] = L"";
  if (status_ != nullptr) GetWindowTextW(status_, status_text, 512);
  RECT sr = {std::max(bp, split), bottom.top, tail_right, bottom.bottom};
  DrawTextW(dc, status_text, -1, &sr,
            DT_SINGLELINE | DT_VCENTER | DT_RIGHT | DT_END_ELLIPSIS | DT_NOPREFIX);
  SelectObject(dc, of);
}

void ManagerWindow::DrawListItem(LPDRAWITEMSTRUCT dis) {
  if (dis->itemID == static_cast<UINT>(-1)) return;
  HDC dc = dis->hDC;
  RECT rc = dis->rcItem;
  // 焦点不在列表（如按 ← 把焦点交给分类树）时不画选中底色：
  // 否则右栏会留着一条「还在选中」的浅蓝条，与左侧焦点位置不一致。
  const bool selected = (dis->itemState & ODS_SELECTED) != 0 && GetFocus() == list_;
  // 选中行用浅蓝底（kAccentSoft），文字保持主文字色 ⇒ 醒目又不刺眼。
  HBRUSH bg = CreateSolidBrush(selected ? fluxui::kAccentSoft : fluxui::kWindowBg);
  FillRect(dc, &rc, bg);
  DeleteObject(bg);
  fluxui::DrawLine(dc, rc.left, rc.bottom - 1, rc.right, rc.bottom - 1, fluxui::kRowDivider);

  wchar_t text[4096];
  text[0] = L'\0';
  if (session_ != nullptr) {
    const auto& rows = session_->visible();
    const int r = static_cast<int>(dis->itemID);
    if (r >= 0 && static_cast<size_t>(r) < rows.size() && rows[r] != nullptr) {
      wcsncpy_s(text, rows[r]->content.c_str(), _TRUNCATE);
    }
  }
  // 换行→空格，单行省略。
  // Task 19：按用户裁决去掉「N 字」与「双击或 Enter 上屏」两行副文本，
  // 每行只留短语正文，单行在整行内垂直居中（行高见 Layout 的 list_row_height）。
  for (wchar_t* p = text; *p; ++p) {
    if (*p == L'\n' || *p == L'\r') *p = L' ';
  }
  const int pad = fluxmanager::MetricsForDpi(dpi_).bottom_padding;
  // Task 20：鼠标悬停的行在尾部露出「编辑」按钮（纯自绘，不进列表文本）。
  const int row = static_cast<int>(dis->itemID);
  RECT br = {};
  if (row == hover_row_) br = EditButtonRect(row);
  const bool show_btn = row == hover_row_ && !IsRectEmpty(&br);
  RECT tr = {rc.left + pad, rc.top, rc.right - pad, rc.bottom};
  if (show_btn) tr.right = std::max<LONG>(tr.left, static_cast<LONG>(br.left) - Scale(8, dpi_));
  HGDIOBJ of = SelectObject(dc, list_text_font_);
  SetTextColor(dc, fluxui::kTextPrimary);
  SetBkMode(dc, TRANSPARENT);
  DrawTextW(dc, text, -1, &tr, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
  SelectObject(dc, of);
  if (show_btn) {
    // 选中行底色是 kSelection，按钮要反着取白底才看得见；未选中行反过来。
    const COLORREF fill = hover_edit_btn_
                              ? fluxui::kDivider
                              : (selected ? fluxui::kWindowBg : fluxui::kSelection);
    fluxui::FillRoundRect(dc, br, Scale(6, dpi_), fill);
    HGDIOBJ bf = SelectObject(dc, meta_font_);
    SetTextColor(dc, fluxui::kAccent);
    SetBkMode(dc, TRANSPARENT);
    RECT btr = br;
    DrawTextW(dc, Tr(L"编辑"), -1, &btr, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    SelectObject(dc, bf);
  }
  // 不画焦点虚线。
}

void ManagerWindow::DrawButton(LPDRAWITEMSTRUCT dis) {
  HDC dc = dis->hDC;
  RECT rc = dis->rcItem;
  const bool pressed = (dis->itemState & ODS_SELECTED) != 0;
  if (dis->hwndItem == add_category_btn_) {  // 侧栏「+」：浅底加号，按下加深
    fluxui::FillRoundRect(dc, rc, Scale(6, dpi_),
                          pressed ? fluxui::kSelection : fluxui::kSidebarBg);
    fluxui::DrawGlyph(dc, plus_icon_font_, fluxui::kGlyphPlus, rc, fluxui::kIconGray);
    return;
  }
  if (dis->CtlID == 1101) {  // 新建：蓝底白字 + 加号
    fluxui::FillRoundRect(dc, rc, Scale(7, dpi_), fluxui::kAccent);
    RECT gr = {rc.left + Scale(10, dpi_), rc.top, rc.left + Scale(26, dpi_), rc.bottom};
    fluxui::DrawGlyph(dc, plus_icon_font_, fluxui::kGlyphPlus, gr, RGB(255, 255, 255));
    RECT tr = {rc.left + Scale(26, dpi_), rc.top, rc.right - Scale(6, dpi_), rc.bottom};
    HGDIOBJ of = SelectObject(dc, button_font_);
    SetTextColor(dc, RGB(255, 255, 255));
    SetBkMode(dc, TRANSPARENT);
    DrawTextW(dc, Tr(L"新建"), -1, &tr, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    SelectObject(dc, of);
  } else {  // 设置：透明底齿轮
    fluxui::FillRoundRect(dc, rc, Scale(7, dpi_), pressed ? fluxui::kSelection : fluxui::kWindowBg);
    fluxui::DrawGlyph(dc, gear_icon_font_, fluxui::kGlyphGear, rc, fluxui::kIconGray);
  }
}

// Task 20：悬停行「编辑」按钮的矩形。行号越界 / 行取不到几何时返回空矩形，
// 绘制与命中判定共用这一个来源，避免两处算法漂移。
RECT ManagerWindow::EditButtonRect(int row) const {
  RECT empty = {};
  if (list_ == nullptr || row < 0 || row >= ListView_GetItemCount(list_)) return empty;
  RECT rc = {};
  if (!ListView_GetItemRect(list_, row, &rc, LVIR_BOUNDS)) return empty;
  const int w = Scale(56, dpi_);
  const int h = Scale(24, dpi_);
  const int cy = (rc.top + rc.bottom) / 2;
  const int right = rc.right - Scale(8, dpi_);
  RECT br = {right - w, cy - h / 2, right, cy + h / 2};
  if (br.left < rc.left) br.left = rc.left;
  return br;
}

void ManagerWindow::SetHoverRow(int row) {
  if (hover_row_ == row) return;
  const int old = hover_row_;
  hover_row_ = row;
  if (list_ == nullptr) return;
  if (old >= 0) ListView_RedrawItems(list_, old, old);
  if (row >= 0) ListView_RedrawItems(list_, row, row);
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
      // Task 20：选中条改「圆角胶囊」。原生已经按 TVS_FULLROWSELECT 把整行涂成 accent，
      // 这里把「上下内缩 2px、半径 7 的圆角矩形」之外的部分（上下留白带 + 四角楔形）蒙回侧栏底色。
      // 不接管主体绘制（不用 CDRF_SKIPDEFAULT）⇒ 展开/折叠按钮、命中测试、键盘行为保持原生。
      if ((cd->nmcd.uItemState & CDIS_SELECTED) != 0) {
        // 左右边界一律钉到控件客户区：TVS_FULLROWSELECT 的高亮本就是整行宽，
        // 不依赖 nmcd.rc 是「整行」还是「文字区」⇒ 胶囊不会在行内被切出内凹缺口。
        RECT row = cd->nmcd.rc;
        RECT client = {0, 0, 0, 0};
        GetClientRect(tree_, &client);
        row.left = client.left;
        row.right = client.right;
        fluxui::MaskInsetRounded(cd->nmcd.hdc, row, Scale(2, dpi_), Scale(7, dpi_),
                                 fluxui::kSidebarBg);
      }
      // 右对齐计数。
      const auto id = static_cast<int64_t>(cd->nmcd.lItemlParam);
      auto it = tree_counts_.find(id);
      if (it != tree_counts_.end()) {
        wchar_t buf[32];
        swprintf_s(buf, L"%d", it->second);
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

// ---- 分类切换滑动指示器（1.5.0）----
// 侧栏左缘留白槽里画一颗强调色胶囊：选中分类变化时它滑过去（计时器驱动、指数逼近）。
// 动画只发生在父窗自绘的留白槽里，树控件不重绘 ⇒ 代价极低。
RECT ManagerWindow::IndicatorGutterRect() const {
  RECT r{};
  if (hwnd_ == nullptr) return r;
  r.left = layout_.sidebar.left;
  r.right = std::max(layout_.sidebar.left, layout_.tree.left);
  r.top = layout_.tree.top;
  r.bottom = layout_.sidebar.bottom;
  return r;
}

void ManagerWindow::UpdateIndicator(bool animate) {
  if (hwnd_ == nullptr || tree_ == nullptr) return;
  int target = -1;
  int height = 0;
  const HTREEITEM sel = TreeView_GetSelection(tree_);
  if (sel != nullptr) {
    RECT ir{};
    if (TreeView_GetItemRect(tree_, sel, &ir, TRUE)) {
      target = layout_.tree.top + ir.top;
      height = ir.bottom - ir.top;
    }
  }
  if (target < 0 || height <= 0) {
    indicator_y_ = -1;
    indicator_target_y_ = -1;
    indicator_h_ = 0;
    if (indicator_timer_ != 0) {
      KillTimer(hwnd_, kIndicatorTimerId);
      indicator_timer_ = 0;
    }
    const RECT gutter = IndicatorGutterRect();
    InvalidateRect(hwnd_, &gutter, FALSE);
    return;
  }
  indicator_target_y_ = target;
  indicator_h_ = height;
  if (indicator_y_ < 0) indicator_y_ = target;  // 首次出现：直接落位，不做「从别处滑入」
  if (!animate) {
    indicator_y_ = target;
    if (indicator_timer_ != 0) {
      KillTimer(hwnd_, kIndicatorTimerId);
      indicator_timer_ = 0;
    }
    const RECT gutter = IndicatorGutterRect();
    InvalidateRect(hwnd_, &gutter, FALSE);
    return;
  }
  if (indicator_timer_ == 0) {
    indicator_timer_ = SetTimer(hwnd_, kIndicatorTimerId, 16, nullptr);
  }
}

void ManagerWindow::AnimateIndicator() {
  if (indicator_timer_ == 0) return;
  if (indicator_target_y_ < 0 || indicator_y_ < 0) {
    KillTimer(hwnd_, kIndicatorTimerId);
    indicator_timer_ = 0;
    return;
  }
  const int diff = indicator_target_y_ - indicator_y_;
  if (diff == 0) {
    KillTimer(hwnd_, kIndicatorTimerId);
    indicator_timer_ = 0;
  } else {
    const int step = diff / 3;  // 指数逼近：越近越慢，落位无硬跳变
    indicator_y_ += (step != 0) ? step : (diff > 0 ? 1 : -1);
  }
  const RECT gutter = IndicatorGutterRect();
  InvalidateRect(hwnd_, &gutter, FALSE);
}

void ManagerWindow::ComputeTreeCounts() {
  if (session_ == nullptr) return;
  // M3：分类计数（根 -1=总数、0=默认直属、各分类=直属），TreeCustomDraw 右对齐绘制。
  tree_counts_.clear();
  int total = 0;
  for (const phrasecore::Phrase& p : session_->library().phrases) {
    ++total;
    ++tree_counts_[p.category_id];
  }
  tree_counts_[-1] = total;
}

void ManagerWindow::RefreshTreeCounts() {
  // 1.6.1：新增 / 编辑 / 删除短语后，分类右侧的计数必须立刻变。
  // 旧实现只有 RefreshTree()（重建整棵树）才重算计数，而 AddPhrase / UpdatePhrase /
  // MovePhrase / DeletePhrase 这几条路径只刷列表 ⇒ 计数一直停在旧值，要等到某次意外
  // 触发 RefreshTree 才纠正（用户报的就是这个）。
  // 这里只重算计数并让树重绘：不重建树项 ⇒ 选中项、展开状态、滚动位置都不动。
  if (tree_ == nullptr || session_ == nullptr) return;
  ComputeTreeCounts();
  RedrawWindow(tree_, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW | RDW_NOERASE);
}

void ManagerWindow::RefreshTree() {
  if (tree_ == nullptr || session_ == nullptr) return;

  ComputeTreeCounts();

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
  root.item.mask = TVIF_TEXT | TVIF_PARAM | TVIF_IMAGE;
  root.item.iImage = 0;
  root.item.pszText = const_cast<LPWSTR>(Tr(L"全部短语"));
  root.item.lParam = static_cast<LPARAM>(-1);
  const HTREEITEM root_item = TreeView_InsertItem(tree_, &root);

  if (root_item != nullptr) {
    TVINSERTSTRUCTW def{};
    def.hParent = root_item;
    def.hInsertAfter = TVI_LAST;
    def.item.mask = TVIF_TEXT | TVIF_PARAM | TVIF_IMAGE;
    def.item.iImage = 0;
    def.item.pszText = const_cast<LPWSTR>(Tr(L"默认分类"));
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
  // 树重建后选中项可能变了：指示器直接落位（不动画，避免刷新时闪一下）。
  UpdateIndicator(false);
}

void ManagerWindow::RefreshList() {
  if (list_ == nullptr || session_ == nullptr) return;
  // M5 计时日志（plan §8 归因）：列表重建是搜索响应与冷启动的主要成本。
  const ULONGLONG t_build = GetTickCount64();
  SendMessageW(list_, WM_SETREDRAW, FALSE, 0);
  // M5 第一棒 A：虚拟列表只更新行数，不再逐行 InsertItem、不在控件内复制文本。
  const auto& rows = session_->visible();
  const int count = static_cast<int>(rows.size());
  int filled = count;
  if (UseVirtualList()) {
    ListView_SetItemCountEx(list_, count, LVSICF_NOINVALIDATEALL);
  } else {
    // M5 二分档位：da43774 之前的非虚拟列表路径（逐行 InsertItem，文本留在控件里）。
    ListView_DeleteAllItems(list_);
    filled = 0;
    for (const phrasecore::Phrase* p : rows) {
      if (p == nullptr) continue;
      LVITEMW item{};
      item.mask = LVIF_TEXT | LVIF_PARAM;
      item.iItem = filled;
      item.pszText = const_cast<LPWSTR>(p->content.c_str());
      item.lParam = static_cast<LPARAM>(p->id);
      ListView_InsertItem(list_, &item);
      ++filled;
    }
  }
  // 行号全部作废：悬停态一并清零，否则刷新后按钮会落在凑巧同号的行上。
  hover_row_ = -1;
  hover_edit_btn_ = false;
  // 对齐旧 DeleteAllItems 语义：清选中/焦点，回顶。
  ListView_SetItemState(list_, -1, 0, LVIS_SELECTED | LVIS_FOCUSED);
  if (filled > 0) ListView_EnsureVisible(list_, 0, FALSE);
  SendMessageW(list_, WM_SETREDRAW, TRUE, 0);
  InvalidateRect(list_, nullptr, TRUE);
  LogToApp(logging::Level::kInfo,
           Tr(L"[perf] list_build_ms=") + std::to_wstring(GetTickCount64() - t_build) +
               Tr(L" rows=") + std::to_wstring(filled));
}

void ManagerWindow::RefreshStatus() {
  if (status_ == nullptr || session_ == nullptr) return;
  std::wstring text = Tr(L"共 ") + std::to_wstring(session_->visible().size()) + Tr(L" 条 / 分类 ") +
                      std::to_wstring(session_->library().categories.size()) + Tr(L" 个");
  if (!session_->last_error().empty()) text += Tr(L"；最近错误：") + session_->last_error();
  SetStatusText(status_, text);
}

// 换语言后重建可见文案：窗口标题、搜索提示、空态、树/列表/状态栏与三个自绘按钮。
// 菜单与气泡在弹出时现查 Tr()，消息框也在弹出时取词，故此处无需处理它们。
void ManagerWindow::ReloadTexts() {
  if (hwnd_ == nullptr) return;
  SetWindowTextW(hwnd_, Tr(L"FluxPhrase 短语管理器"));
  if (search_ != nullptr) {
    SendMessageW(search_, EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(Tr(L"搜索短语")));
  }
  if (empty_ != nullptr) {
    SetWindowTextW(empty_, Tr(L"暂无短语：点右上角『新建』添加，或用右键菜单导入。"));
  }
  RefreshTree();
  RefreshList();
  RefreshEmptyState();
  RefreshStatus();
  Layout();
  const HWND buttons[] = {settings_btn_, new_btn_, add_category_btn_};
  for (HWND button : buttons) {
    if (button != nullptr) InvalidateRect(button, nullptr, FALSE);
  }
  InvalidateRect(hwnd_, nullptr, FALSE);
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
      // M4：多行 EDIT 可能把粘贴的多行文本带进搜索词，过滤掉 CR/LF。
      std::wstring cleaned;
      cleaned.reserve(query.size());
      for (wchar_t ch : query) {
        if (ch == L'\r' || ch == L'\n') continue;
        cleaned.push_back(ch);
      }
      query.swap(cleaned);
    }
  }
  // M5 计时日志（plan §8「搜索过滤响应 ≤50 ms @5,000 条」）：
  // 计时范围 = 过滤 + 列表重建 + 状态栏刷新（用户能看到的整段响应）。
  const ULONGLONG t0 = GetTickCount64();
  ApplyPerfDelayForNegativeControl();  // M5 负控钩子（默认无延迟）
  if (session_ != nullptr) session_->SetSearch(query);

  // M3：菜单栏已撤；搜索态排序禁用改由 ShowListContextMenu 灰化 1104/1105 承担。

  RefreshList();
  RefreshEmptyState();
  RefreshStatus();
  const size_t hits = session_ != nullptr ? session_->visible().size() : 0;
  LogToApp(logging::Level::kInfo,
           Tr(L"[perf] search_filter_ms=") + std::to_wstring(GetTickCount64() - t0) +
               Tr(L" hits=") + std::to_wstring(hits));
}

void ManagerWindow::OnTreeSelection(NMTREEVIEWW* tv) {
  if (session_ == nullptr || tv == nullptr) return;
  current_category_id_ = static_cast<int64_t>(tv->itemNew.lParam);
  session_->SetSelectedCategory(current_category_id_);
  RefreshList();
  RefreshEmptyState();
  RefreshStatus();
  UpdateIndicator(true);  // 分类切换：指示器滑向新选中项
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

void ManagerWindow::ShowListContextMenu(POINT pt) {
  if (list_ == nullptr) return;
  POINT client = pt;
  ScreenToClient(list_, &client);
  LVHITTESTINFO hit{};
  hit.pt = client;
  const int row = ListView_HitTest(list_, &hit);
  HMENU menu = CreatePopupMenu();
  if (menu == nullptr) return;
  if (row >= 0) {
    AppendMenuW(menu, MF_STRING, 1102, Tr(L"编辑短语"));
    AppendMenuW(menu, MF_STRING, 1103, Tr(L"删除短语"));
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    const bool search = GetWindowTextLengthW(search_) > 0;
    AppendMenuW(menu, MF_STRING | (search ? MF_GRAYED : 0), kCmdPhraseUp, Tr(L"上移"));
    AppendMenuW(menu, MF_STRING | (search ? MF_GRAYED : 0), kCmdPhraseDown, Tr(L"下移"));
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
  } else {
    AppendMenuW(menu, MF_STRING, 1101, Tr(L"新建短语"));
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
  }
  // 导入 / 导出：两个分支都给（空态文案「或用右键菜单导入」要变成真的）。
  AppendMenuW(menu, MF_STRING, kCmdImport, Tr(L"导入短语库"));
  AppendMenuW(menu, MF_STRING, kCmdExport, Tr(L"导出短语库"));
  SetForegroundWindow(hwnd_);
  TrackPopupMenuEx(menu, TPM_RIGHTBUTTON, pt.x, pt.y, hwnd_, nullptr);
  DestroyMenu(menu);
}

void ManagerWindow::ShowTreeContextMenu(POINT pt) {
  HMENU menu = CreatePopupMenu();
  if (menu == nullptr) return;
  AppendMenuW(menu, MF_STRING, 1201, Tr(L"新建分类"));
  const bool editable = current_category_id_ > 0;  // 全部/默认分类不可重命名/删除
  AppendMenuW(menu, MF_STRING | (editable ? 0 : MF_GRAYED), 1202, Tr(L"重命名分类"));
  AppendMenuW(menu, MF_STRING | (editable ? 0 : MF_GRAYED), 1203, Tr(L"删除分类"));
  AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
  AppendMenuW(menu, MF_STRING, kCmdImport, Tr(L"导入短语库"));
  AppendMenuW(menu, MF_STRING, kCmdExport, Tr(L"导出短语库"));
  SetForegroundWindow(hwnd_);
  TrackPopupMenuEx(menu, TPM_RIGHTBUTTON, pt.x, pt.y, hwnd_, nullptr);
  DestroyMenu(menu);
}

namespace {

// 导入确认框：与 ConfirmDestructive 同构（YES/NO，默认「否」）。
bool ConfirmTask(HWND owner, const wchar_t* instruction, const std::wstring& content) {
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
  return MessageBoxW(owner, content.c_str(), instruction, MB_YESNO | MB_ICONQUESTION) == IDYES;
}

// 默认导出文件名：fluxphrase-library-yyyyMMdd-HHmmss.yaml
std::wstring DefaultExportName() {
  SYSTEMTIME st{};
  GetLocalTime(&st);
  auto two = [](int v) { return (v < 10 ? L"0" : L"") + std::to_wstring(v); };
  return std::wstring(L"fluxphrase-library-") + std::to_wstring(st.wYear) + two(st.wMonth) +
         two(st.wDay) + L"-" + two(st.wHour) + two(st.wMinute) + two(st.wSecond) + L".yaml";
}

// 文件对话框过滤器：多字符串以 \0 分隔、末尾双 \0（不能用 += 追加含 \0 的字面量）。
std::wstring LibraryFileFilter() {
  std::wstring filter = Tr(L"FluxPhrase 短语库 (*.yaml)");
  filter.push_back(L'\0');
  filter += L"*.yaml";
  filter.push_back(L'\0');
  filter += Tr(L"所有文件 (*.*)");
  filter.push_back(L'\0');
  filter += L"*.*";
  filter.push_back(L'\0');
  filter.push_back(L'\0');
  return filter;
}

// 导入 / 导出统计文案（key 与源码字面量逐字节一致，中英文各一套句式）。
std::wstring TransferSummaryText(const fluxmanager::LibraryImportPreview& preview) {
  const int added_categories =
      preview.stats.categories_added + preview.stats.categories_restored;
  const int reused_categories = preview.stats.categories_reused;
  const int added_phrases = preview.stats.phrases_added + preview.stats.phrases_restored;
  const int skipped = preview.stats.phrases_skipped_duplicate +
                      preview.stats.phrases_skipped_no_category;
  std::wstring text;
  if (preview.restored) {
    text += Tr(L"原样恢复（当前短语库为空）");
    text += L"\n";
  }
  text += Tr(L"新增分类 ") + std::to_wstring(added_categories) + Tr(L" 个（复用 ") +
          std::to_wstring(reused_categories) + Tr(L" 个）");
  text += L"\n";
  text += Tr(L"新增短语 ") + std::to_wstring(added_phrases) + Tr(L" 条（跳过重复 ") +
          std::to_wstring(skipped) + Tr(L" 条）");
  text += L"\n";
  text += Tr(L"现有数据不会被删除。");
  return text;
}

}  // namespace

void ManagerWindow::ExportLibrary(HWND owner) {
  if (session_ == nullptr || hwnd_ == nullptr) return;
  // owner：文件对话框 / 提示框的父窗口。右键菜单路径传 hwnd_；
  //        设置卡「数据」页传设置卡句柄（否则文件对话框会开在设置卡后面）。
  const HWND dialog_owner = (owner != nullptr) ? owner : hwnd_;

  wchar_t file_name[MAX_PATH] = {};
  const std::wstring def_name = DefaultExportName();
  const size_t copy_len = def_name.size() < MAX_PATH - 1 ? def_name.size() : MAX_PATH - 1;
  for (size_t i = 0; i < copy_len; ++i) file_name[i] = def_name[i];

  const std::wstring filter = LibraryFileFilter();
  OPENFILENAMEW ofn{};
  ofn.lStructSize = sizeof(ofn);
  ofn.hwndOwner = dialog_owner;
  ofn.lpstrFilter = filter.c_str();
  ofn.lpstrFile = file_name;
  ofn.nMaxFile = MAX_PATH;
  ofn.lpstrDefExt = L"yaml";
  ofn.lpstrTitle = Tr(L"导出短语库");
  ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;
  if (!GetSaveFileNameW(&ofn)) return;  // 用户取消
  const std::wstring target(file_name);

  // 拒绝把导出副本写回程序自己正在用的库文件：那等于用快照覆盖正在用的数据。
  if (fluxmanager::SameFilePath(target, session_->path())) {
    MessageBoxW(dialog_owner, Tr(L"不能导出到程序自己的短语库文件"), Tr(L"导出短语库失败"),
                MB_OK | MB_ICONERROR);
    return;
  }

  fluxmanager::LibraryExportSummary sum;
  std::wstring err;
  if (!fluxmanager::ExportLibraryToFile(session_->library(), target, true, &sum, &err)) {
    MessageBoxW(dialog_owner, (std::wstring(Tr(L"导出短语库失败")) + L"\n" + err).c_str(),
                Tr(L"导出短语库失败"), MB_OK | MB_ICONERROR);
    return;
  }

  std::wstring note = Tr(L"已导出 ") + std::to_wstring(sum.phrases) + Tr(L" 条短语、") +
                      std::to_wstring(sum.categories) + Tr(L" 个分类到：") + L"\n" + target;
  if (!sum.backup_path.empty()) note += Tr(L"（同名旧文件已备份）");
  MessageBoxW(dialog_owner, note.c_str(), Tr(L"导出完成"), MB_OK | MB_ICONINFORMATION);
}

void ManagerWindow::ImportLibrary(HWND owner) {
  if (session_ == nullptr || hwnd_ == nullptr) return;
  const HWND dialog_owner = (owner != nullptr) ? owner : hwnd_;

  wchar_t file_name[MAX_PATH] = {};
  const std::wstring filter = LibraryFileFilter();
  OPENFILENAMEW ofn{};
  ofn.lStructSize = sizeof(ofn);
  ofn.hwndOwner = dialog_owner;
  ofn.lpstrFilter = filter.c_str();
  ofn.lpstrFile = file_name;
  ofn.nMaxFile = MAX_PATH;
  ofn.lpstrTitle = Tr(L"导入短语库");
  ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
  if (!GetOpenFileNameW(&ofn)) return;  // 用户取消
  const std::wstring source(file_name);

  // 导入程序自己正在用的库文件没有意义（合并结果与现状相同），直接拒绝。
  if (fluxmanager::SameFilePath(source, session_->path())) {
    MessageBoxW(dialog_owner, Tr(L"不能导入程序自己的短语库文件"), Tr(L"导入短语库失败"),
                MB_OK | MB_ICONERROR);
    return;
  }

  phrasecore::Library incoming;
  std::wstring parse_err;
  if (!phrasecore::ParseLibraryFile(source, &incoming, &parse_err)) {
    MessageBoxW(dialog_owner, (std::wstring(Tr(L"无法读取所选文件")) + L"\n" + parse_err).c_str(),
                Tr(L"导入短语库失败"), MB_OK | MB_ICONERROR);
    return;
  }

  // 先在内存里预演（现有库不动），用户确认后再落盘。
  fluxmanager::LibraryImportPreview preview;
  std::wstring preview_err;
  if (!fluxmanager::PreviewLibraryImport(session_->library(), incoming, &preview,
                                         &preview_err)) {
    MessageBoxW(dialog_owner, (std::wstring(Tr(L"导入短语库失败")) + L"\n" + preview_err).c_str(),
                Tr(L"导入短语库失败"), MB_OK | MB_ICONERROR);
    return;
  }
  if (!ConfirmTask(dialog_owner, Tr(L"确认导入短语库"), TransferSummaryText(preview))) return;

  phrasecore::LibraryMergeStats stats;
  if (!session_->ImportLibrary(incoming, &stats)) {
    MessageBoxW(dialog_owner,
                (std::wstring(Tr(L"导入短语库失败")) + L"\n" + session_->last_error()).c_str(),
                Tr(L"导入短语库失败"), MB_OK | MB_ICONERROR);
    return;
  }

  RefreshTree();
  RefreshList();
  RefreshEmptyState();
  RefreshStatus();

  MessageBoxW(dialog_owner, (std::wstring(Tr(L"导入完成")) + L"\n" + TransferSummaryText(preview)).c_str(),
              Tr(L"导入短语库"), MB_OK | MB_ICONINFORMATION);
}

// 把迁移包里的短语库字节合并进当前库（语义同「导入短语库」：合并，不删现有数据）。
// 本函数不弹确认框 —— 确认由调用方（整机迁移包流程）统一做一次。
bool ManagerWindow::ImportLibraryFromBytes(const std::string& library_bytes,
                                           std::wstring* summary, std::wstring* error) {
  if (session_ == nullptr || hwnd_ == nullptr) {
    if (error != nullptr) *error = L"manager window is not ready";
    return false;
  }

  phrasecore::Library incoming;
  std::wstring parse_err;
  if (!phrasecore::ParseLibraryBytes(library_bytes, &incoming, &parse_err)) {
    if (error != nullptr) *error = parse_err;
    return false;
  }
  // 先在内存里预演（现有库不动），确认合并结果后再落盘。
  fluxmanager::LibraryImportPreview preview;
  std::wstring preview_err;
  if (!fluxmanager::PreviewLibraryImport(session_->library(), incoming, &preview,
                                         &preview_err)) {
    if (error != nullptr) *error = preview_err;
    return false;
  }
  phrasecore::LibraryMergeStats stats;
  if (!session_->ImportLibrary(incoming, &stats)) {
    if (error != nullptr) *error = session_->last_error();
    return false;
  }
  ReloadLibraryViews();
  if (summary != nullptr) *summary = TransferSummaryText(preview);
  if (error != nullptr) error->clear();
  return true;
}

void ManagerWindow::ReloadLibraryViews() {
  RefreshTree();
  RefreshList();
  RefreshEmptyState();
  RefreshStatus();
}

// 整机迁移包导出：保存对话框 → 打包（短语库 + 设置字节）→ 原子写盘。
void ManagerWindow::ExportMigrationPackage(HWND owner, const std::string& config_bytes) {
  if (session_ == nullptr || hwnd_ == nullptr) return;
  const HWND dialog_owner = (owner != nullptr) ? owner : hwnd_;

  SYSTEMTIME st{};
  GetLocalTime(&st);
  wchar_t def_buf[80] = {};
  swprintf_s(def_buf, L"FluxPhrase-backup-%04d%02d%02d-%02d%02d%02d.fluxpkg", st.wYear, st.wMonth,
             st.wDay, st.wHour, st.wMinute, st.wSecond);
  wchar_t file_name[MAX_PATH] = {};
  const std::wstring def_name(def_buf);
  const size_t copy_len = def_name.size() < MAX_PATH - 1 ? def_name.size() : MAX_PATH - 1;
  for (size_t i = 0; i < copy_len; ++i) file_name[i] = def_name[i];

  std::wstring filter = std::wstring(Tr(L"FluxPhrase 整机迁移包 (*.fluxpkg)"));
  filter.push_back(L'\0');
  filter += L"*.fluxpkg";
  filter.push_back(L'\0');
  filter.push_back(L'\0');

  OPENFILENAMEW ofn{};
  ofn.lStructSize = sizeof(ofn);
  ofn.hwndOwner = dialog_owner;
  ofn.lpstrFilter = filter.c_str();
  ofn.lpstrFile = file_name;
  ofn.nMaxFile = MAX_PATH;
  ofn.lpstrTitle = Tr(L"导出整机迁移包");
  ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;
  if (!GetSaveFileNameW(&ofn)) return;  // 用户取消

  const std::wstring target(file_name);
  // 拒绝把迁移包写回程序自己正在用的库文件。
  if (fluxmanager::SameFilePath(target, session_->path())) {
    MessageBoxW(dialog_owner, Tr(L"导出迁移包失败"), Tr(L"导出迁移包失败"), MB_OK | MB_ICONERROR);
    return;
  }
  std::wstring err;
  if (!fluxmanager::ExportMigrationPackage(session_->library(), config_bytes, fluxmanager::kVersion,
                                           target, true, &err)) {
    MessageBoxW(dialog_owner, (std::wstring(Tr(L"导出迁移包失败")) + L"\n" + err).c_str(),
                Tr(L"导出迁移包失败"), MB_OK | MB_ICONERROR);
    return;
  }
  MessageBoxW(dialog_owner, (std::wstring(Tr(L"已导出整机迁移包到：")) + target).c_str(),
              Tr(L"迁移包导出完成"), MB_OK | MB_ICONINFORMATION);
}

// 整机迁移包导入（第一步）：打开对话框 → 返回所选文件路径。真正的解析在调用方做。
bool ManagerWindow::ImportMigrationPackage(HWND owner, std::wstring* path) {
  if (session_ == nullptr || hwnd_ == nullptr) return false;
  const HWND dialog_owner = (owner != nullptr) ? owner : hwnd_;

  wchar_t file_name[MAX_PATH] = {};
  std::wstring filter = std::wstring(Tr(L"FluxPhrase 整机迁移包 (*.fluxpkg)"));
  filter.push_back(L'\0');
  filter += L"*.fluxpkg";
  filter.push_back(L'\0');
  filter.push_back(L'\0');

  OPENFILENAMEW ofn{};
  ofn.lStructSize = sizeof(ofn);
  ofn.hwndOwner = dialog_owner;
  ofn.lpstrFilter = filter.c_str();
  ofn.lpstrFile = file_name;
  ofn.nMaxFile = MAX_PATH;
  ofn.lpstrTitle = Tr(L"导入整机迁移包");
  ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
  if (!GetOpenFileNameW(&ofn)) return false;
  if (path != nullptr) *path = std::wstring(file_name);
  return true;
}

int64_t ManagerWindow::SelectedPhraseId() const {
  if (list_ == nullptr || session_ == nullptr) return 0;
  const int index = ListView_GetNextItem(list_, -1, LVNI_SELECTED);
  if (index < 0) return 0;
  const auto& rows = session_->visible();
  if (static_cast<size_t>(index) >= rows.size() || rows[index] == nullptr) return 0;
  return rows[index]->id;
}

void ManagerWindow::SelectPhrase(int64_t id) {
  if (list_ == nullptr || session_ == nullptr || id <= 0) return;
  const auto& rows = session_->visible();
  for (size_t i = 0; i < rows.size(); ++i) {
    if (rows[i] == nullptr || rows[i]->id != id) continue;
    ListView_SetItemState(list_, static_cast<int>(i), LVIS_SELECTED | LVIS_FOCUSED,
                          LVIS_SELECTED | LVIS_FOCUSED);
    ListView_EnsureVisible(list_, static_cast<int>(i), FALSE);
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
  if (!fluxmanager::ShowPhraseDialog(hwnd_, dpi_, false, session_->library(), seed, &result,
                                     &ManagerWindow::CreateCategoryInlineThunk, this)) {
    return;
  }
  if (!session_->AddPhrase(result.content, result.code, result.category_id)) {
    RefreshStatus();
    return;
  }

  RefreshTreeCounts();  // 1.6.1：新增后分类右侧的计数立刻更新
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
  RefreshTreeCounts();  // 1.6.1：改分类后两侧分类的计数立刻更新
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
  const std::wstring content = Tr(L"「") + preview + Tr(L"」将被永久删除，此操作不可撤销。");
  if (!ConfirmDestructive(hwnd_, Tr(L"删除短语"), content)) return;

  if (!session_->DeletePhrase(id)) {
    RefreshStatus();
    return;
  }
  RefreshTreeCounts();  // 1.6.1：删除后分类右侧的计数立刻更新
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
  const std::wstring content = Tr(L"「") + category->name + Tr(L"」删除后：") +
                               std::to_wstring(phrase_count) + Tr(L" 条短语将归入默认分类、") +
                               std::to_wstring(child_count) + Tr(L" 个子分类将提升为顶级；此操作不可撤销。");
  if (!ConfirmDestructive(hwnd_, Tr(L"删除分类"), content)) return;

  if (!session_->DeleteCategory(id)) {
    RefreshStatus();
    return;
  }
  RefreshTree();  // 选中项已消失，RefreshTree 会回落到根并回写镜像
  RefreshList();
  RefreshEmptyState();
  RefreshStatus();
}

// ---- 新建短语内联建分类（PhraseDialog 的回调）----

bool ManagerWindow::CreateCategoryInlineThunk(void* context, HWND dialog, int64_t parent_id,
                                              int64_t* out_id) {
  auto* self = static_cast<ManagerWindow*>(context);
  if (self == nullptr) return false;
  return self->CreateCategoryInline(dialog, parent_id, out_id);
}

// 先弹分类框（owner = 短语弹窗，保证层叠与模态），成功后 AddCategory 并回读新 id。
bool ManagerWindow::CreateCategoryInline(HWND dialog, int64_t parent_id, int64_t* out_id) {
  if (session_ == nullptr || hwnd_ == nullptr) return false;

  std::vector<int64_t> before;
  before.reserve(session_->library().categories.size());
  for (const phrasecore::Category& c : session_->library().categories) before.push_back(c.id);

  fluxmanager::CategoryDialogSeed seed;
  seed.parent_id = parent_id > 0 ? parent_id : 0;
  fluxmanager::CategoryDialogResult result;
  HWND owner = (dialog != nullptr && IsWindow(dialog)) ? dialog : hwnd_;
  if (!fluxmanager::ShowCategoryDialog(owner, dpi_, false, session_->library(), 0, seed,
                                       &result)) {
    return false;  // 用户取消：下拉保持原选择
  }
  if (!session_->AddCategory(result.name, result.parent_id)) {
    RefreshStatus();
    return false;
  }
  RefreshTree();
  RefreshList();
  RefreshEmptyState();
  RefreshStatus();

  // 新 id = 与调用前 id 集合的差（AddCategory 不返回 id）。
  int64_t created = 0;
  for (const phrasecore::Category& c : session_->library().categories) {
    if (std::find(before.begin(), before.end(), c.id) == before.end()) {
      created = c.id;
      break;
    }
  }
  if (out_id != nullptr) *out_id = created;
  return created > 0;
}

void ManagerWindow::ShowAbout() {
  if (hwnd_ == nullptr) return;
  const std::wstring version = fluxmanager::FormatVersion();
  TaskDialogWrap(hwnd_, Tr(L"关于 FluxPhrase"), version.c_str(), Tr(L"M2 管理窗口"), TDCBF_OK_BUTTON);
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

  // 「全部短语」视图：scope = 当前可见整张列表（非搜索态即全库），整表平铺重排；
  // 单分类视图仍按被移动行的分类桶重排（D-4）。
  const bool all_phrases = !IsSingleCategoryView(current_category_id_);
  std::vector<int64_t> scope;
  if (all_phrases) {
    const auto& rows = session_->visible();
    scope.reserve(rows.size());
    for (const phrasecore::Phrase* row : rows)
      if (row != nullptr) scope.push_back(row->id);
  } else {
    scope = ScopePhraseIds(phrase->category_id);
  }
  const std::vector<int64_t> next = fluxmanager::MoveWithin(scope, id, delta);
  if (next == scope) {
    RefreshStatus();  // 已在边界：顺序未变，不写盘、不改选中（Step3 第 4 条）
    return;
  }
  // 失败（含 D-5 搜索态守卫）只刷状态栏，让 session 的 last_error 可见。
  const bool ok = all_phrases ? session_->ReorderAllPhrases(next)
                              : session_->ReorderPhrases(phrase->category_id, next);
  if (!ok) {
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
  // 选中行底色取决于焦点（DrawListItem 用 GetFocus()==list_ 判定）：焦点进出列表时
  // 整表重画一次，确保 ←/→ 切焦点后底色立刻跟着变，而不是等下一次偶然重绘。
  if (self != nullptr && (msg == WM_SETFOCUS || msg == WM_KILLFOCUS)) {
    InvalidateRect(hwnd, nullptr, FALSE);
  }
  // Task 20：悬停行右侧的「编辑」按钮。列表里没有真实子控件（整行 ownerdraw），
  // 所以悬停跟踪、命中判定、点击路由都在这里：光标落在行上 ⇒ 该行尾部画出按钮；
  // 左键落在按钮矩形内 ⇒ 先选中该行再进编辑，并吃掉这次按下（不让它变成拖动起点）。
  if (self != nullptr && msg == WM_SETCURSOR && LOWORD(lp) == HTCLIENT) {
    POINT pt = {};
    if (GetCursorPos(&pt) && ScreenToClient(hwnd, &pt)) {
      LVHITTESTINFO hit = {};
      hit.pt = pt;
      const int row = ListView_HitTest(hwnd, &hit);
      const RECT br = self->EditButtonRect(row);
      if (row >= 0 &&
          (hit.flags & (LVHT_ONITEMLABEL | LVHT_ONITEMICON | LVHT_ONITEMSTATEICON)) != 0 &&
          PtInRect(&br, pt) != FALSE) {
        SetCursor(LoadCursorW(nullptr, IDC_HAND));
        return TRUE;
      }
    }
  }
  if (self != nullptr &&
      (msg == WM_MOUSEMOVE || msg == WM_MOUSELEAVE || msg == WM_LBUTTONDOWN ||
       msg == WM_LBUTTONDBLCLK)) {
    if (msg == WM_MOUSELEAVE) {
      self->list_hover_track_ = false;
      self->hover_edit_btn_ = false;
      self->SetHoverRow(-1);
    } else {
      POINT pt = {};
      pt.x = static_cast<short>(LOWORD(lp));
      pt.y = static_cast<short>(HIWORD(lp));
      LVHITTESTINFO hit = {};
      hit.pt = pt;
      const int row = ListView_HitTest(hwnd, &hit);
      const bool on_row =
          row >= 0 &&
          (hit.flags & (LVHT_ONITEMLABEL | LVHT_ONITEMICON | LVHT_ONITEMSTATEICON)) != 0;
      // 命中几何只算一次：光标、点击路由与绘制共用同一矩形。
      RECT br = {};
      if (on_row) br = self->EditButtonRect(row);
      if (msg == WM_MOUSEMOVE) {
        if (!self->list_hover_track_) {
          TRACKMOUSEEVENT tme = {};
          tme.cbSize = sizeof(tme);
          tme.dwFlags = TME_LEAVE;
          tme.hwndTrack = hwnd;
          if (TrackMouseEvent(&tme)) self->list_hover_track_ = true;
        }
        self->SetHoverRow(on_row ? row : -1);
        const bool over = on_row && PtInRect(&br, pt) != FALSE;
        if (over != self->hover_edit_btn_) {
          self->hover_edit_btn_ = over;
          if (on_row) ListView_RedrawItems(hwnd, row, row);
        }
      } else if (on_row && PtInRect(&br, pt) != FALSE) {
        // 双击与单击同义：都进编辑（列表默认双击 = 上屏，这里不能落回去）。
        if (self->session_ != nullptr) {
          const auto& rows = self->session_->visible();
          if (row >= 0 && static_cast<size_t>(row) < rows.size() && rows[row] != nullptr) {
            self->SelectPhrase(rows[row]->id);
            self->EditPhrase();
          }
        }
        return 0;
      }
    }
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
      // M3：Delete = 删除选中短语（走 WM_COMMAND 1103，确认/状态逻辑复用）。
      if (wp == VK_DELETE) {
        SendMessageW(self->hwnd_, WM_COMMAND, static_cast<WPARAM>(1103), 0);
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
  // 树滚动后，选中行在客户区里的位置变了：指示器跟着重新落位（不动画）。
  if (self != nullptr && (msg == WM_VSCROLL || msg == WM_MOUSEWHEEL)) {
    WNDPROC orig = self->tree_proc_;
    LRESULT r = orig != nullptr ? CallWindowProcW(orig, hwnd, msg, wp, lp)
                                 : DefWindowProcW(hwnd, msg, wp, lp);
    self->UpdateIndicator(false);
    return r;
  }
  WNDPROC original = self != nullptr ? self->tree_proc_ : nullptr;
  if (original != nullptr) return CallWindowProcW(original, hwnd, msg, wp, lp);
  return DefWindowProcW(hwnd, msg, wp, lp);
}

LRESULT CALLBACK ManagerWindow::SearchSubclassProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
  HWND parent = GetParent(hwnd);
  ManagerWindow* self = nullptr;
  if (parent != nullptr) {
    self = reinterpret_cast<ManagerWindow*>(GetWindowLongPtrW(parent, GWLP_USERDATA));
  }
  if (self != nullptr && (msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN) && wp == VK_ESCAPE) {
    ShowWindow(self->hwnd_, SW_HIDE);
    return 0;
  }
  // M4：搜索框改多行 EDIT ⇒ 回车会插入换行，这里吞掉回车并把焦点移到列表，
  // 保持单行搜索框时代的操作习惯（回车 = 进列表）。
  // 两处都要拦：WM_KEYDOWN 拦掉默认处理，WM_CHAR 拦掉 TranslateMessage 生成的 '\r'。
  if (msg == WM_CHAR && wp == 13) return 0;
  if (self != nullptr && msg == WM_KEYDOWN && wp == VK_RETURN) {
    self->FocusList();
    return 0;
  }
  WNDPROC original = self != nullptr ? self->search_proc_ : nullptr;
  const LRESULT result = original != nullptr ? CallWindowProcW(original, hwnd, msg, wp, lp)
                                             : DefWindowProcW(hwnd, msg, wp, lp);
  if (msg == WM_PAINT && self != nullptr && self->search_icon_font_ != nullptr) {
    // EDIT 无 ownerdraw：原过程画完后叠加放大镜图标（左边距已在排版矩形里留出）。
    HDC dc = GetDC(hwnd);
    if (dc != nullptr) {
      RECT rc{};
      GetClientRect(hwnd, &rc);
      const RECT gr = {rc.left + Scale(10, self->dpi_), rc.top, rc.left + Scale(24, self->dpi_),
                       rc.bottom};
      fluxui::DrawGlyph(dc, self->search_icon_font_, fluxui::kGlyphSearch, gr,
                        fluxui::kTextSecondary);
      ReleaseDC(hwnd, dc);
    }
  }
  // 尺寸/字体/DPI 变了 ⇒ 重新算垂直居中的排版矩形。
  if (self != nullptr &&
      (msg == WM_SIZE || msg == WM_FONTCHANGE || msg == WM_DPICHANGED)) {
    self->UpdateSearchTextMetrics();
  }
  return result;
}

LRESULT CALLBACK ManagerWindow::ButtonSubclassProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
  HWND parent = GetParent(hwnd);
  ManagerWindow* self = nullptr;
  if (parent != nullptr) {
    self = reinterpret_cast<ManagerWindow*>(GetWindowLongPtrW(parent, GWLP_USERDATA));
  }
  if (self != nullptr && (msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN) && wp == VK_ESCAPE) {
    ShowWindow(self->hwnd_, SW_HIDE);
    return 0;
  }
  WNDPROC original = self != nullptr ? self->button_proc_ : nullptr;
  if (original != nullptr) return CallWindowProcW(original, hwnd, msg, wp, lp);
  return DefWindowProcW(hwnd, msg, wp, lp);
}

void ManagerWindow::OnListBeginDrag(int i_item, POINT screen_pt) {
  drag_kind_ = DragKind::kNone;
  drag_all_phrases_ = false;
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
  // 「全部短语」视图（current_category_id_ == -1）：语义 = 整张可见列表平铺重排，
  // 拖到哪落到哪（跨其它分类行也生效）。scope 取全部可见行 id（非搜索态即全库短语），
  // 提交走 ReorderAllPhrases；单分类视图仍按被拖行所属分类桶内重排（ReorderPhrases）。

  // 坐标只用于插入线几何与兜底命中；被拖行以通知结构的 iItem 为准（D-F1/D-F2）。
  POINT client = screen_pt;
  ScreenToClient(list_, &client);
  const ListHitProbe probe = ProbeListHit(list_, client);
  const int anchor = ListDragAnchor(i_item, probe.hit_index);
  if (anchor < 0) {
    SetDragHint(DragRejectHint(DragReject::kRowUnresolved));
    return;
  }
  int64_t id = 0;
  if (session_ != nullptr) {
    const auto& rows = session_->visible();
    if (anchor >= 0 && static_cast<size_t>(anchor) < rows.size() && rows[anchor] != nullptr) {
      id = rows[anchor]->id;
    }
  }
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
  drag_all_phrases_ = !IsSingleCategoryView(current_category_id_);
  if (drag_all_phrases_) {
    drag_scope_owner_ = 0;  // 整表重排不使用 owner
    drag_scope_ids_.clear();
    const auto& rows = session_->visible();
    drag_scope_ids_.reserve(rows.size());
    for (const phrasecore::Phrase* row : rows)
      if (row != nullptr) drag_scope_ids_.push_back(row->id);
  } else {
    drag_scope_owner_ = phrase->category_id;  // 单分类视图取行自身的分类
    drag_scope_ids_ = ScopePhraseIds(phrase->category_id);
  }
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
  // TVN_BEGINDRAGW 的被拖节点在 itemNew（itemOld 只是拖拽前的旧选中项）：取 itemOld 会
  // 把拖拽错连到上次选中的节点，选中根节点时则因 id<=0 直接拒绝起拖 —— 分类拖拽失效根因。
  HTREEITEM item = tv != nullptr ? tv->itemNew.hItem : nullptr;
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
  drag_mark_row_ = -1;  // 树的插入线由 TVM_SETINSERTMARK 管理，复用不了列表行号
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
    // 「全部短语」视图 scope 即整张可见列表，bucket_rows = 全部行下标（桶内插入槽 = 平铺位）；
    // 单分类视图记下本分类成员当前可见行下标（升序），纯函数据此把任意行与列表末尾空白
    // 换算成桶内插入槽 —— 混合视图里它们不再是死区。
    drag_same_scope_ = true;
    const auto& rows = session_->visible();
    int64_t hit_id = 0;
    if (probe.hit_index >= 0 && static_cast<size_t>(probe.hit_index) < rows.size() &&
        rows[static_cast<size_t>(probe.hit_index)] != nullptr) {
      hit_id = rows[static_cast<size_t>(probe.hit_index)]->id;
    }
    std::vector<int> bucket_rows;
    bucket_rows.reserve(drag_scope_ids_.size());
    for (int i = 0; i < static_cast<int>(rows.size()); ++i) {
      const phrasecore::Phrase* row = rows[static_cast<size_t>(i)];
      if (row != nullptr && IndexOfId(drag_scope_ids_, row->id) >= 0) {
        bucket_rows.push_back(i);
      }
    }
    const ListDropTarget target =
        ResolveListDropTarget(probe, hit_id, client.y, drag_scope_ids_, bucket_rows);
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
  // 未命中节点或落在界外 → 取消。插入线走 TreeView 原生 TVM_SETINSERTMARK
  // （wParam = fAfter：TRUE 画在节点下方），每帧按当前落点更新，取消/结束统一清除。
  POINT client = screen;
  ScreenToClient(tree_, &client);
  RECT bounds{};
  GetClientRect(tree_, &bounds);
  drag_inside_ = PtInRect(&bounds, client) != FALSE;
  const HTREEITEM target = drag_inside_ ? HitTestTreeItem(tree_, client) : nullptr;
  if (target == nullptr) {
    drag_insert_index_ = -1;
    drag_same_scope_ = true;  // 未命中 = 取消语义：不得残留上一帧的跨父级状态（m-3）
    SendMessageW(tree_, TVM_SETINSERTMARK, FALSE, 0);
    return;
  }
  const int64_t target_id = GetTreeItemId(tree_, target);
  const phrasecore::Category* target_cat = session_->library().FindCategory(target_id);
  drag_same_scope_ = target_cat != nullptr && target_cat->parent_id == drag_scope_owner_;
  RECT row{};
  if (GetTreeItemRect(tree_, target, &row)) {
    const int target_index = IndexOfId(drag_scope_ids_, target_id);
    drag_insert_index_ = RowInsertIndex(target_index, client.y, row.top, row.bottom);
    if (drag_same_scope_ && drag_insert_index_ >= 0) {
      const WPARAM after = drag_insert_index_ > target_index ? TRUE : FALSE;
      SendMessageW(tree_, TVM_SETINSERTMARK, after, reinterpret_cast<LPARAM>(target));
    } else {
      SendMessageW(tree_, TVM_SETINSERTMARK, FALSE, 0);
    }
  } else {
    drag_insert_index_ = -1;
    SendMessageW(tree_, TVM_SETINSERTMARK, FALSE, 0);
  }
}

void ManagerWindow::OnDragButtonUp() {
  if (drag_kind_ == DragKind::kNone || session_ == nullptr) return;
  const DragKind kind = drag_kind_;
  const std::vector<int64_t> scope = drag_scope_ids_;
  const int from = drag_from_index_;
  const int64_t moved_id = drag_item_id_;
  const int64_t owner = drag_scope_owner_;
  const bool all_phrases = drag_all_phrases_;
  const DragDecision decision =
      DecideDrag(from, drag_insert_index_, static_cast<int>(scope.size()), drag_inside_,
                 drag_same_scope_);
  EndDragCapture();

  if (decision.action == DragAction::kCancel) {
    SetDragHint(Tr(kHintDragCancelled));  // fixup3 O1：语义仍是取消（计划 :908），只是别让上一帧残留
    return;
  }
  if (decision.action == DragAction::kCrossScope) {
    SetDragHint(Tr(kHintCrossScope));  // D-7：跨父级只提示，不执行
    return;
  }
  if (decision.action == DragAction::kNoChange) {
    RefreshStatus();
    return;
  }

  const std::vector<int64_t> next = ApplyDragOrder(scope, from, decision.insert_index);
  if (next == scope) return;  // 顺序未变：不写盘、不改选中
  const bool ok =
      kind == DragKind::kList
          ? (all_phrases ? session_->ReorderAllPhrases(next)
                         : session_->ReorderPhrases(owner, next))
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
  if (drag_kind_ == DragKind::kTree && tree_ != nullptr) {
    SendMessageW(tree_, TVM_SETINSERTMARK, FALSE, 0);
  }
  drag_mark_shown_ = false;
  drag_kind_ = DragKind::kNone;
  drag_scope_ids_.clear();
  drag_item_id_ = 0;
  drag_all_phrases_ = false;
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
