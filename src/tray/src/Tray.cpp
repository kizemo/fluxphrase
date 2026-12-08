#include "fluxconfig/I18n.h"
#include "fluxtray/Tray.h"

#include <windows.h>
#include <shellapi.h>

#include <cstdint>
#include <cstring>
#include <cwchar>
#include <string>

namespace fluxphrase {
namespace tray {

const wchar_t* const kSingleInstanceMutexName = L"Local\\FluxPhrase.SingleInstance.v1";

namespace {

// 单实例互斥体名：默认用 kSingleInstanceMutexName。
// 环境变量 FLUXPHRASE_INSTANCE_NAME 可指定另一个名字，让测试探针与用户已安装的实例
// 在同一台机器上并存（未设置时行为完全不变）。
std::wstring SingleInstanceMutexName() {
  static const std::wstring name = [] {
    wchar_t buf[128] = {};
    const DWORD n = GetEnvironmentVariableW(L"FLUXPHRASE_INSTANCE_NAME", buf, 128);
    if (n == 0 || n >= 128) return std::wstring(kSingleInstanceMutexName);
    // "Local" + 分隔符（十六进制转义，避免源码里出现裸反斜杠）+ 名称 + 后缀。
    return std::wstring(L"Local\x5C") + std::wstring(buf, n) + L".SingleInstance.v1";
  }();
  return name;
}

// 托盘图标 ID 与提示文本。
constexpr UINT kTrayIconId = 1;
constexpr int kTrayIconSize = 16;
constexpr wchar_t kTrayTip[] = L"FluxPhrase";

// 品牌色占位（M6 会用正式 .ico 替换本生成图标）。
constexpr COLORREF kBrandColor = RGB(0x1B, 0x5E, 0xD6);

// 写错误串：分配失败也不能把异常抛给调用方（托盘/单实例失败一律降级处理）。
void SetError(std::wstring* error, const wchar_t* what, DWORD code) {
  if (!error) return;
  try {
    std::wstring msg(what);
    if (code != 0) {
      msg += Tr(L"（错误码 ");
      msg += std::to_wstring(static_cast<unsigned long>(code));
      msg += Tr(L"）");
    }
    *error = msg;
  } catch (...) {
    // 写不进去就算了：调用方只要求"失败时有原因"，不要求一定写成功。
  }
}

// 成功路径清空错误串（同样不允许抛异常）。
void ClearError(std::wstring* error) {
  if (!error) return;
  try {
    error->clear();
  } catch (...) {
  }
}

}  // namespace

// ---------------------------------------------------------------- 单实例守卫

bool SingleInstanceGuard::Acquire(std::wstring* error) {
  // 已经持有锁：直接返回 true。
  // 不能重跑 CreateMutexW——自己持有的互斥体同样会让 CreateMutexW 报
  // ERROR_ALREADY_EXISTS，那样会把"我持有"误报成"别人在跑"。
  if (handle_ != nullptr) {
    ClearError(error);
    return true;
  }

  HANDLE h = CreateMutexW(nullptr, TRUE, SingleInstanceMutexName().c_str());
  if (h == nullptr) {
    const DWORD err = GetLastError();
    SetError(error, Tr(L"创建单实例互斥体失败"), err);
    return false;
  }
  // GetLastError 必须在 CreateMutexW 之后立即取，中间不能夹别的 API 调用。
  const DWORD err = GetLastError();
  if (err == ERROR_ALREADY_EXISTS) {
    // 已有实例在跑：只关掉**自己这份**重复句柄。
    // CloseHandle 不改变互斥体的归属；绝不能调 ReleaseMutex（那会误解别人的锁）。
    // 这份句柄必须关：否则命名对象仍然存活，后续 CreateMutexW 仍会报 183。
    CloseHandle(h);
    SetError(error, Tr(L"已有实例在运行：命名互斥体已存在（ERROR_ALREADY_EXISTS）"), err);
    return false;
  }

  handle_ = h;
  ClearError(error);
  return true;
}

void SingleInstanceGuard::Release() {
  if (handle_ != nullptr) {
    CloseHandle(handle_);
    handle_ = nullptr;
  }
}

SingleInstanceGuard::~SingleInstanceGuard() { Release(); }

// ---------------------------------------------------------------- 占位图标

HICON CreateAppIcon(int size) {
  if (size <= 0) return nullptr;

  // 优先用 exe 内嵌的图标资源（由 logo 生成的 16~256 多尺寸 .ico）：
  // LoadImage 会按请求尺寸挑最接近的那一帧，缩放质量由系统负责。
  // 只有资源缺失（未编进 exe / 独立测试 exe）时才回落到下面的 GDI 占位图。
  HICON from_resource = static_cast<HICON>(
      LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(kAppIconResourceId), IMAGE_ICON,
                 size, size, LR_DEFAULTCOLOR));
  if (from_resource != nullptr) return from_resource;

  // 32bpp 自顶向下 DIB：GDI 往里画品牌色，最后再逐像素补 alpha。
  BITMAPINFO bi = {};
  bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
  bi.bmiHeader.biWidth = size;
  bi.bmiHeader.biHeight = -size;  // 负高度 = 自顶向下
  bi.bmiHeader.biPlanes = 1;
  bi.bmiHeader.biBitCount = 32;
  bi.bmiHeader.biCompression = BI_RGB;

  HDC screen = GetDC(nullptr);
  if (screen == nullptr) return nullptr;
  void* bits = nullptr;
  HBITMAP color = CreateDIBSection(screen, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
  ReleaseDC(nullptr, screen);
  if (color == nullptr || bits == nullptr) {
    if (color != nullptr) DeleteObject(color);
    return nullptr;
  }

  // 用 GDI 把形状画进 DIB 段：整块品牌色 + 居中白字 F。
  HDC dc = CreateCompatibleDC(nullptr);
  if (dc == nullptr) {
    DeleteObject(color);
    return nullptr;
  }
  HGDIOBJ prev = SelectObject(dc, color);
  RECT rc = {0, 0, size, size};  // DrawTextW 要可写 RECT
  HBRUSH brush = CreateSolidBrush(kBrandColor);
  if (brush != nullptr) {
    FillRect(dc, &rc, brush);
    DeleteObject(brush);
  }
  SetBkMode(dc, TRANSPARENT);
  SetTextColor(dc, RGB(255, 255, 255));
  HFONT font = CreateFontW(size, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                           DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                           ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
  HGDIOBJ prev_font = (font != nullptr) ? SelectObject(dc, font) : nullptr;
  DrawTextW(dc, L"F", 1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
  if (prev_font != nullptr) SelectObject(dc, prev_font);
  if (font != nullptr) DeleteObject(font);
  SelectObject(dc, prev);
  DeleteDC(dc);

  // alpha 修正：GDI 不写 alpha 通道，缺省值是 0 ⇒ 图标整块透明。
  std::uint32_t* px = static_cast<std::uint32_t*>(bits);
  const std::size_t count = static_cast<std::size_t>(size) * static_cast<std::size_t>(size);
  for (std::size_t i = 0; i < count; ++i) {
    px[i] = (px[i] & 0x00FFFFFFu) | 0xFF000000u;
  }

  // AND 掩膜：1bpp 全 0 = 整块不透明。
  BITMAPINFO mask_info = {};
  mask_info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
  mask_info.bmiHeader.biWidth = size;
  mask_info.bmiHeader.biHeight = size;  // 掩膜用自底向上
  mask_info.bmiHeader.biPlanes = 1;
  mask_info.bmiHeader.biBitCount = 1;
  mask_info.bmiHeader.biCompression = BI_RGB;

  HDC mask_screen = GetDC(nullptr);
  void* mask_bits = nullptr;
  HBITMAP mask = (mask_screen != nullptr)
                     ? CreateDIBSection(mask_screen, &mask_info, DIB_RGB_COLORS, &mask_bits, nullptr, 0)
                     : nullptr;
  if (mask_screen != nullptr) ReleaseDC(nullptr, mask_screen);
  if (mask == nullptr || mask_bits == nullptr) {
    if (mask != nullptr) DeleteObject(mask);
    DeleteObject(color);
    return nullptr;
  }
  // 1bpp 每行按 4 字节对齐：整块清 0。
  const std::size_t mask_row = ((static_cast<std::size_t>(size) + 31u) / 32u) * 4u;
  std::memset(mask_bits, 0, mask_row * static_cast<std::size_t>(size));

  ICONINFO icon_info = {};
  icon_info.fIcon = TRUE;
  icon_info.hbmColor = color;
  icon_info.hbmMask = mask;
  HICON icon = CreateIconIndirect(&icon_info);

  // CreateIconIndirect 会复制位图，临时位图在这里释放（不漏 GDI 对象）。
  DeleteObject(color);
  DeleteObject(mask);
  return icon;  // 失败时为 nullptr
}

// ---------------------------------------------------------------- 托盘图标

bool TrayIcon::Add(HWND owner, UINT callback_message, std::wstring* error) {
  data_ = NOTIFYICONDATAW{};
  data_.cbSize = sizeof(NOTIFYICONDATAW);
  data_.hWnd = owner;
  data_.uID = kTrayIconId;
  data_.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
  data_.uCallbackMessage = callback_message;
  // 托盘用小图标尺寸（随 DPI 变：100% = 16，150% = 24）；多尺寸 ico 里挑最接近的一帧。
  int tray_icon_size = GetSystemMetrics(SM_CXSMICON);
  if (tray_icon_size <= 0) tray_icon_size = kTrayIconSize;
  data_.hIcon = CreateAppIcon(tray_icon_size);
  if (data_.hIcon == nullptr) {
    SetError(error, Tr(L"生成托盘图标失败"), 0);
    return false;
  }
  wcsncpy_s(data_.szTip, kTrayTip, _TRUNCATE);

  if (!Shell_NotifyIconW(NIM_ADD, &data_)) {
    const DWORD err = GetLastError();
    DestroyIcon(data_.hIcon);
    data_.hIcon = nullptr;
    SetError(error, Tr(L"注册托盘图标失败（Shell_NotifyIcon NIM_ADD）"), err);
    return false;
  }
  added_ = true;
  ClearError(error);
  return true;
}

bool TrayIcon::Remove() {
  if (!added_) {
    // 没添加过：安全空操作（但仍清掉可能残留的图标句柄）。
    if (data_.hIcon != nullptr) {
      DestroyIcon(data_.hIcon);
      data_.hIcon = nullptr;
    }
    return true;
  }
  const BOOL ok = Shell_NotifyIconW(NIM_DELETE, &data_);
  added_ = false;
  if (data_.hIcon != nullptr) {
    DestroyIcon(data_.hIcon);
    data_.hIcon = nullptr;
  }
  return ok != FALSE;
}

bool TrayIcon::Notify(const wchar_t* title, const wchar_t* text) {
  if (!added_ || title == nullptr || text == nullptr) return false;
  const DWORD saved_flags = data_.uFlags;
  data_.uFlags = NIF_INFO;
  wcsncpy_s(data_.szInfoTitle, title, _TRUNCATE);
  wcsncpy_s(data_.szInfo, text, _TRUNCATE);
  data_.dwInfoFlags = NIIF_INFO | NIIF_WARNING;
  const BOOL ok = Shell_NotifyIconW(NIM_MODIFY, &data_);
  data_.uFlags = saved_flags;
  data_.dwInfoFlags = 0;
  return ok != FALSE;
}

int TrayIcon::ShowContextMenu(HWND owner) {
  try {
    HMENU menu = CreatePopupMenu();
    if (menu == nullptr) return -1;
    // 三项一律 MF_STRING：显示界面 / 设置 / 退出在 M1 都要可点。
    // 文案按用户 2026-12-08 裁决：首项叫「显示界面」（命令 ID 仍是 kOpenManager）。
    AppendMenuW(menu, MF_STRING, static_cast<UINT>(MenuCommand::kOpenManager), Tr(L"显示界面"));
    AppendMenuW(menu, MF_STRING, static_cast<UINT>(MenuCommand::kOpenSettings), Tr(L"设置"));
    AppendMenuW(menu, MF_STRING, static_cast<UINT>(MenuCommand::kExit), Tr(L"退出"));

    // owner 必须是本进程窗口：TrackPopupMenuEx 的 hwnd 参数只在调用线程自己的
    // 窗口上有效。旧写法传的是当时的前台窗口（explorer / 终端，属于别的进程），
    // 菜单因此创建失败且不显示（2026-12-08 实测 #32768 菜单窗口数 = 0）。
    // 先把自己提到前台，否则菜单在失去焦点后不会自动消失。
    SetForegroundWindow(owner);
    POINT pt = {0, 0};
    GetCursorPos(&pt);
    const UINT cmd = TrackPopupMenuEx(menu,
                                      TPM_RIGHTBUTTON | TPM_RETURNCMD | TPM_NONOTIFY,
                                      pt.x, pt.y, owner, nullptr);
    // 菜单退出后补一条 WM_NULL：不补的话下一次点击托盘只会激活本进程，
    // 要点两次才出菜单（Win32 托盘菜单的经典怪癖）。
    PostMessageW(owner, WM_NULL, 0, 0);
    // TPM_NONOTIFY 不接管菜单所有权，句柄必须自己释放（旧代码从不释放）。
    DestroyMenu(menu);
    if (cmd == 0) return -1;  // 用户取消 / ESC
    return static_cast<int>(cmd);
  } catch (...) {
    return -1;
  }
}

}  // namespace tray
}  // namespace fluxphrase
