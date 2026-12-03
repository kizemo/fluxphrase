#pragma once

// 托盘宿主：隐藏消息窗口 + 托盘图标 + 消息循环。
// 只消费 flux-tray（TrayIcon）；诊断日志由 main 负责，本类不依赖 logging/config。

#include <windows.h>

#include <string>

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

 private:
  static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
  LRESULT HandleMessage(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);

  HWND hwnd_ = nullptr;
  UINT taskbar_created_ = 0;   // RegisterWindowMessageW(L"TaskbarCreated")
  bool menu_active_ = false;   // 菜单弹出期间禁止重入
  fluxphrase::tray::TrayIcon tray_;
};

}  // namespace fluxphrase::app
