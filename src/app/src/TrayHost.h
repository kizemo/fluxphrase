#pragma once

// 托盘宿主：隐藏消息窗口 + 托盘图标 + 消息循环。
// 只消费 flux-tray（TrayIcon）；诊断日志由 main 负责，本类不依赖 logging/config。

#include <windows.h>

#include <functional>
#include <string>
#include <utility>

#include "fluxtray/Tray.h"

namespace fluxphrase::app {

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

  // Alt+. 全局热键：切换管理器窗口显示/隐藏；由 main 接线到 ManagerWindow::ToggleVisible。
  void SetOnToggleManager(std::function<void()> fn) { on_toggle_manager_ = std::move(fn); }

  // 托盘「设置」菜单项 / 管理器设置按钮；由 main 接线到 ShowSettingsDialog。
  void SetOnOpenSettings(std::function<void()> fn) { on_open_settings_ = std::move(fn); }

 private:
  static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
  LRESULT HandleMessage(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);

  HWND hwnd_ = nullptr;
  UINT taskbar_created_ = 0;   // RegisterWindowMessageW(L"TaskbarCreated")
  bool menu_active_ = false;   // 菜单弹出期间禁止重入
  std::function<void()> on_open_manager_;
  std::function<void()> on_toggle_manager_;
  std::function<void()> on_open_settings_;
  fluxphrase::tray::TrayIcon tray_;
};

}  // namespace fluxphrase::app
