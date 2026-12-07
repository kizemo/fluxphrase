#include "fluxconfig/I18n.h"
#include "TrayHost.h"

#include <windows.h>

#include <string>

#include "fluxconfig/Hotkey.h"

namespace fluxphrase::app {

namespace {
constexpr UINT kTrayCallbackMessage = WM_APP + 1;
constexpr wchar_t kWindowClass[] = L"FluxPhraseTrayHost";
constexpr int kHotkeyId = 1;        // 正式全局热键 ID（WM_HOTKEY 的 wParam）
constexpr int kHotkeyProbeId = 99;  // 冲突探测用临时 ID
}  // namespace

TrayHost::~TrayHost() {
  // Remove 幂等：内部 NIM_DELETE 并释放 HICON。
  tray_.Remove();
  if (hwnd_ != nullptr) {
    UnregisterHotKey(hwnd_, kHotkeyId);  // 幂等；WM_DESTROY 亦注销。
    DestroyWindow(hwnd_);
    hwnd_ = nullptr;
  }
}

bool TrayHost::Start(std::wstring* error) {
  taskbar_created_ = RegisterWindowMessageW(L"TaskbarCreated");

  WNDCLASSEXW wc{};
  wc.cbSize = sizeof(wc);
  wc.lpfnWndProc = &TrayHost::WndProc;
  wc.hInstance = GetModuleHandleW(nullptr);
  wc.lpszClassName = kWindowClass;
  if (!RegisterClassExW(&wc)) {
    if (error != nullptr) *error = Tr(L"RegisterClassExW 失败");
    return false;
  }
  // WS_OVERLAPPED 不带 WS_VISIBLE，之后也不 ShowWindow ⇒ 隐藏消息窗口。
  hwnd_ = CreateWindowExW(0, kWindowClass, L"FluxPhrase", WS_OVERLAPPED,
                          0, 0, 0, 0, nullptr, nullptr, wc.hInstance, this);
  if (hwnd_ == nullptr) {
    if (error != nullptr) *error = Tr(L"CreateWindowExW 失败");
    return false;
  }
  // TrayIcon::Add 内部生成 16px 占位图标并 NIM_ADD（实际 API 不收外部 HICON）。
  if (!tray_.Add(hwnd_, kTrayCallbackMessage, error)) return false;
  // 全局热键不在这里写死：由 main 读配置后调 ApplyHotkey（默认 Alt+.）。
  return true;
}

// 注册 / 探测全局热键。
// RegisterHotKey 失败且 GetLastError()==ERROR_HOTKEY_ALREADY_REGISTERED ⇒ 别的程序占了。
HotkeyStatus TrayHost::TestHotkey(const std::wstring& text, std::wstring* error) {
  fluxphrase::config::HotkeySpec spec{};
  if (!fluxphrase::config::ParseHotkey(text, &spec)) {
    if (error != nullptr) *error = Tr(L"热键格式无效（需形如 Ctrl+Shift+K）");
    return HotkeyStatus::kInvalid;
  }
  if (hwnd_ == nullptr) {
    if (error != nullptr) *error = Tr(L"托盘宿主尚未启动");
    return HotkeyStatus::kFailed;
  }
  // 已经是当前生效的组合 ⇒ 是本进程自己占着，不算冲突。
  if (hotkey_active_ && hotkey_text_ == text) return HotkeyStatus::kOk;
  // 同线程重复注册同一组合会返回 ERROR_HOTKEY_ALREADY_REGISTERED，
  // 所以探测必须用另一个 ID，且探测完立刻注销。
  if (!RegisterHotKey(hwnd_, kHotkeyProbeId, spec.modifiers, spec.vk)) {
    const DWORD err = GetLastError();
    if (error != nullptr) {
      *error = (err == ERROR_HOTKEY_ALREADY_REGISTERED)
                   ? Tr(L"该组合键已被其他程序占用")
                   : Tr(L"检测全局热键失败（错误码 ") + std::to_wstring(err) + Tr(L"）");
    }
    return (err == ERROR_HOTKEY_ALREADY_REGISTERED) ? HotkeyStatus::kConflict
                                                    : HotkeyStatus::kFailed;
  }
  UnregisterHotKey(hwnd_, kHotkeyProbeId);
  return HotkeyStatus::kOk;
}

HotkeyStatus TrayHost::ApplyHotkey(const std::wstring& text, std::wstring* error) {
  fluxphrase::config::HotkeySpec spec{};
  if (!fluxphrase::config::ParseHotkey(text, &spec)) {
    if (error != nullptr) *error = Tr(L"热键格式无效（需形如 Ctrl+Shift+K）");
    return HotkeyStatus::kInvalid;
  }
  if (hwnd_ == nullptr) {
    if (error != nullptr) *error = Tr(L"托盘宿主尚未启动");
    return HotkeyStatus::kFailed;
  }
  if (hotkey_active_ && hotkey_text_ == text) return HotkeyStatus::kOk;
  // 先探冲突：冲突时不摘掉正在用的热键。
  const HotkeyStatus probe = TestHotkey(text, error);
  if (probe != HotkeyStatus::kOk) return probe;

  if (hotkey_active_) UnregisterHotKey(hwnd_, kHotkeyId);
  hotkey_active_ = false;
  if (!RegisterHotKey(hwnd_, kHotkeyId, spec.modifiers, spec.vk)) {
    const DWORD err = GetLastError();
    if (error != nullptr) {
      *error = (err == ERROR_HOTKEY_ALREADY_REGISTERED)
                   ? Tr(L"该组合键已被其他程序占用")
                   : Tr(L"注册全局热键失败（错误码 ") + std::to_wstring(err) + Tr(L"）");
    }
    return (err == ERROR_HOTKEY_ALREADY_REGISTERED) ? HotkeyStatus::kConflict
                                                    : HotkeyStatus::kFailed;
  }
  hotkey_active_ = true;
  hotkey_text_ = text;
  return HotkeyStatus::kOk;
}

void TrayHost::NotifyHotkeyConflict(const std::wstring& hotkey_text) {
  const std::wstring title = Tr(L"FluxPhrase 快捷键冲突");
  const std::wstring body = Tr(L"全局热键 ") + hotkey_text +
                             Tr(L" 已被其他程序占用，当前不生效。可在「设置」里更换。");
  tray_.Notify(title.c_str(), body.c_str());
}

int TrayHost::Run() {
  MSG msg{};
  BOOL ret = 0;
  while ((ret = GetMessageW(&msg, nullptr, 0, 0)) != 0) {
    if (ret == -1) return 1;  // 消息循环出错：非零退出
    TranslateMessage(&msg);
    DispatchMessageW(&msg);
  }
  return static_cast<int>(msg.wParam);
}

LRESULT CALLBACK TrayHost::WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
  TrayHost* self = nullptr;
  if (msg == WM_NCCREATE) {
    const auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
    self = static_cast<TrayHost*>(cs->lpCreateParams);
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
  } else {
    self = reinterpret_cast<TrayHost*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
  }
  if (self != nullptr) return self->HandleMessage(hwnd, msg, wp, lp);
  return DefWindowProcW(hwnd, msg, wp, lp);
}

LRESULT TrayHost::HandleMessage(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
  if (msg == WM_HOTKEY && wp == static_cast<WPARAM>(kHotkeyId)) {
    // M5：先记时刻再回调，main 用它算「热键 → 面板可见」耗时。
    last_hotkey_tick_ = GetTickCount64();
    if (on_toggle_manager_) on_toggle_manager_();
    return 0;
  }
  if (msg == kTrayCallbackMessage) {
    // 传统托盘回调（NOTIFYICONDATAW.uVersion = 0）：lParam 是鼠标消息。
    const UINT mouse = static_cast<UINT>(lp);
    if (mouse == WM_LBUTTONDBLCLK) {
      if (on_open_manager_) on_open_manager_();
      return 0;
    }
    if (mouse == WM_RBUTTONUP || mouse == WM_CONTEXTMENU) {
      if (menu_active_) return 0;  // 菜单模态期间不重入
      menu_active_ = true;
      // I-2 路由：把弹出时刻的前台窗口传给 ShowContextMenu，
      // 由其转交 TrackPopupMenuEx（owner 仅用于 SetForegroundWindow）。
      const HWND foreground = GetForegroundWindow();
      const int cmd = tray_.ShowContextMenu(hwnd, foreground);
      menu_active_ = false;
      if (cmd == static_cast<int>(fluxphrase::tray::MenuCommand::kExit)) {
        DestroyWindow(hwnd);  // ⇒ WM_DESTROY ⇒ PostQuitMessage
      } else if (cmd == static_cast<int>(fluxphrase::tray::MenuCommand::kOpenManager)) {
        if (on_open_manager_) on_open_manager_();
      } else if (cmd == static_cast<int>(fluxphrase::tray::MenuCommand::kOpenSettings)) {
        if (on_open_settings_) on_open_settings_();
      }
    }
    return 0;
  }
  if (taskbar_created_ != 0 && msg == taskbar_created_) {
    // Explorer 重启后托盘图标丢失：重新 NIM_ADD（N-20 携带项）。
    // Start 尚未完成（hwnd_ 未赋值）时跳过，避免与 Start 里的 Add 重复注册。
    if (hwnd_ == nullptr) return 0;
    // 先 Remove 释放旧 HICON，规避重复 Add 的句柄泄漏（N-21）；
    // Explorer 重启后 NIM_DELETE 可能失败，Remove 仍会清句柄，忽略其返回值。
    tray_.Remove();
    std::wstring err;
    tray_.Add(hwnd, kTrayCallbackMessage, &err);
    return 0;
  }
  if (msg == WM_CLOSE) {
    DestroyWindow(hwnd);
    return 0;
  }
  if (msg == WM_DESTROY) {
    UnregisterHotKey(hwnd_, kHotkeyId);  // 幂等；析构 DestroyWindow 前亦注销。
    hotkey_active_ = false;
    hwnd_ = nullptr;
    PostQuitMessage(0);
    return 0;
  }
  return DefWindowProcW(hwnd, msg, wp, lp);
}

}  // namespace fluxphrase::app
