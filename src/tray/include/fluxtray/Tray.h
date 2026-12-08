#pragma once

// 托盘图标 / 单实例支持。
// 纯 Win32：不依赖 yaml-cpp / phrase-core / logging，保持本库自洽。
//
// 注意：本头文件公开了 HANDLE / HWND / HICON / NOTIFYICONDATAW，
// 因此包含 windows.h 与 shellapi.h（WIN32_LEAN_AND_MEAN 下必须显式包含 shellapi.h）。

#include <windows.h>
#include <shellapi.h>

#include <string>

namespace fluxphrase::tray {

// 单实例命名互斥体名（plan D2 裁决）。
// Local\ 前缀 = 不跨会话可见；带版本号便于未来改协议。
extern const wchar_t* const kSingleInstanceMutexName;

// 托盘右键菜单命令 ID；与上层消息分发一一对应。
enum class MenuCommand : int {
  kOpenManager = 1001,
  kOpenSettings = 1002,
  kExit = 1003,
};

// 命名互斥体单实例守卫：进程启动时 Acquire()，拿到锁即本进程是唯一实例。
class SingleInstanceGuard {
 public:
  // 获取单实例锁。成功返回 true；已有实例在跑（或创建失败）返回 false，
  // 并把可读原因（含 Win32 错误码）写进 *error（error 允许传 nullptr）。
  // 幂等：已经持有锁时再调用直接返回 true，不重复创建句柄。
  bool Acquire(std::wstring* error);

  // 释放锁（CloseHandle）。幂等：可重复调用；从未持有时是安全空操作。
  void Release();

  ~SingleInstanceGuard();

 private:
  HANDLE handle_ = nullptr;
};

// 应用图标资源 ID：与 src/app/fluxphrase-app.rc 里的 `ICON` 语句一一对应。
// 两端共用这一个常量，避免 101 这个魔数在 rc 与 C++ 里各写一份而漂移。
inline constexpr int kAppIconResourceId = 101;

// 取应用图标（exe 内嵌的 kAppIconResourceId 资源，按 size 挑最合适的帧）。
// 资源缺失时回落到运行时用 GDI 生成的占位图标，保证没有资源也能起托盘。
// 失败返回 nullptr；调用方负责 DestroyIcon。
HICON CreateAppIcon(int size);

// 托盘图标包装（Shell_NotifyIcon 的薄封装）。
class TrayIcon {
 public:
  // 注册托盘图标。成功返回 true；失败写 error 并返回 false。
  bool Add(HWND owner, UINT callback_message, std::wstring* error);

  // 移除托盘图标。没添加过 / 已移除后再调用都是安全空操作（返回 true）。
  bool Remove();

  // 托盘气泡提醒（Shell_NotifyIcon NIM_MODIFY + NIF_INFO）。
  // 没添加过图标 / 参数为空 / 系统拒绝 ⇒ 返回 false（调用方可忽略）。
  bool Notify(const wchar_t* title, const wchar_t* text);

  // 弹出托盘右键菜单，返回被选中的 MenuCommand 值（1001/1002/1003）；
  // 用户取消 / 菜单创建失败 ⇒ 返回 -1。永不抛异常。
  //
  // owner 必须是本进程自己的窗口：TrackPopupMenuEx 的 hwnd 参数跨进程无效，
  // 传别的进程窗口（旧写法传 GetForegroundWindow()）会让菜单静默不显示。
  int ShowContextMenu(HWND owner);

 private:
  NOTIFYICONDATAW data_{};
  bool added_ = false;
};

}  // namespace fluxphrase::tray
