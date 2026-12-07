#pragma once

// 托盘宿主：隐藏消息窗口 + 托盘图标 + 消息循环。
// 只消费 flux-tray（TrayIcon）；诊断日志由 main 负责，本类不依赖 logging/config。

#include <windows.h>

#include <functional>
#include <string>
#include <utility>

#include "fluxtray/Tray.h"

namespace fluxphrase::app {

// 全局热键注册结果。
enum class HotkeyStatus {
  kOk = 0,    // 注册成功 / 该组合键可用
  kConflict,  // 已被其它程序占用（ERROR_HOTKEY_ALREADY_REGISTERED）
  kInvalid,   // 热键文本非法
  kFailed,    // 其它失败（宿主未启动 / Win32 错误）
};

class TrayHost {
 public:
  TrayHost() = default;
  ~TrayHost();

  TrayHost(const TrayHost&) = delete;
  TrayHost& operator=(const TrayHost&) = delete;

  // 创建隐藏消息窗口（WS_OVERLAPPED，不 WS_VISIBLE）并注册托盘图标。
  // 失败返回 false 并把原因写进 *error（error 允许传 nullptr）。
  bool Start(std::wstring* error);

  // 消息循环；返回退出码（WM_QUIT 的 wParam）。
  int Run();

  // 托盘「管理编辑器」菜单项 / 双击图标时触发；由 main 接线到 ManagerWindow::Show。
  void SetOnOpenManager(std::function<void()> fn) { on_open_manager_ = std::move(fn); }

  // 全局热键：切换管理器窗口显示/隐藏；由 main 接线到 ManagerWindow::ToggleVisible。
  void SetOnToggleManager(std::function<void()> fn) { on_toggle_manager_ = std::move(fn); }

  // 托盘「设置」菜单项 / 管理器设置按钮；由 main 接线到 ShowSettingsDialog。
  void SetOnOpenSettings(std::function<void()> fn) { on_open_settings_ = std::move(fn); }

  // 应用全局热键：先探冲突再换键；冲突时保留原热键并返回 kConflict。
  // 失败原因写进 *error（error 允许传 nullptr）。
  HotkeyStatus ApplyHotkey(const std::wstring& text, std::wstring* error);

  // 只检测不占用：临时 ID 注册成功后立刻注销，判断该组合键是否被别的程序占用。
  HotkeyStatus TestHotkey(const std::wstring& text, std::wstring* error);

  // 当前生效的全局热键文本（注册失败时为空）。
  const std::wstring& hotkey_text() const { return hotkey_text_; }

  // 当前全局热键是否真的注册成功（被别的程序占用时为 false）。
  bool hotkey_active() const { return hotkey_active_; }

  // 最近一次热键消息被处理时的 GetTickCount64() 时刻；0 = 还没按过热键。
  // 供 main 测「热键 → 面板可见」耗时（plan §8 的计时日志口径）。
  ULONGLONG last_hotkey_tick() const { return last_hotkey_tick_; }

  // 托盘气泡提醒：全局热键与其它程序冲突 / 未生效。
  void NotifyHotkeyConflict(const std::wstring& hotkey_text);

 private:
  static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
  LRESULT HandleMessage(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);

  HWND hwnd_ = nullptr;
  UINT taskbar_created_ = 0;   // RegisterWindowMessageW(L"TaskbarCreated")
  bool menu_active_ = false;   // 菜单弹出期间禁止重入
  std::function<void()> on_open_manager_;
  std::function<void()> on_toggle_manager_;
  std::function<void()> on_open_settings_;
  std::wstring hotkey_text_;    // 当前注册成功的热键文本
  ULONGLONG last_hotkey_tick_ = 0;  // 热键消息处理时刻（M5 性能计时用）
  bool hotkey_active_ = false;  // 热键是否注册成功
  fluxphrase::tray::TrayIcon tray_;
};

}  // namespace fluxphrase::app
