#include "harness.h"
#include "fluxtray/Tray.h"

#include <windows.h>

#include <cstddef>
#include <cstring>
#include <string>
#include <vector>

using fluxphrase::tray::CreateAppIcon;
using fluxphrase::tray::SingleInstanceGuard;

namespace {

// ---------------------------------------------------------------- 本文件自带助手
//
// 不依赖 test/fixtures 夹具目录，不读写真实用户数据，不依赖挂钟时间。
// 托盘/互斥体相关断言全部按 Win32 语义直接判定。

// 造一个 32bpp 参考图标（DIB 段 + 1bpp 全 0 掩膜），逐像素把 alpha 设成 alpha_value。
// 用作"读回路径对照组"：同一套读回代码必须能区分 alpha=0x00 与 alpha=0xFF，
// 否则对被测图标的 alpha 断言就可能是"探针根本看不见 alpha"的假绿。
HICON MakeReferenceIcon(int size, unsigned char alpha_value) {
  BITMAPINFO bi = {};
  bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
  bi.bmiHeader.biWidth = size;
  bi.bmiHeader.biHeight = -size;  // 自顶向下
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

  HDC dc = CreateCompatibleDC(nullptr);
  if (dc == nullptr) {
    DeleteObject(color);
    return nullptr;
  }
  HGDIOBJ prev = SelectObject(dc, color);
  RECT rc = {0, 0, size, size};
  HBRUSH brush = CreateSolidBrush(RGB(0x10, 0x20, 0x30));
  if (brush != nullptr) {
    FillRect(dc, &rc, brush);
    DeleteObject(brush);
  }
  SelectObject(dc, prev);
  DeleteDC(dc);

  unsigned int* px = static_cast<unsigned int*>(bits);
  for (int i = 0; i < size * size; ++i) {
    px[i] = (px[i] & 0x00FFFFFFu) | (static_cast<unsigned int>(alpha_value) << 24);
  }

  BITMAPINFO mask_info = {};
  mask_info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
  mask_info.bmiHeader.biWidth = size;
  mask_info.bmiHeader.biHeight = size;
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
  const std::size_t row = ((static_cast<std::size_t>(size) + 31u) / 32u) * 4u;
  std::memset(mask_bits, 0, row * static_cast<std::size_t>(size));

  ICONINFO info = {};
  info.fIcon = TRUE;
  info.hbmColor = color;
  info.hbmMask = mask;
  HICON icon = CreateIconIndirect(&info);
  DeleteObject(color);
  DeleteObject(mask);
  return icon;
}

// 读回 HICON 颜色位图里每个像素的 alpha（BGRA 的第 4 字节）。
// 读不回（不是 32bpp / 尺寸对不上 / GetDIBits 失败）⇒ 返回 false；
// 绝不把"读不回"当成"读到了"。
bool ReadIconAlpha(HICON icon, int size, std::vector<unsigned char>* alpha_out) {
  if (icon == nullptr || size <= 0) return false;
  ICONINFO info = {};
  if (!GetIconInfo(icon, &info)) return false;
  if (info.hbmColor == nullptr) return false;

  BITMAP bmp = {};
  if (GetObjectW(info.hbmColor, sizeof(BITMAP), &bmp) == 0) return false;
  if (bmp.bmBitsPixel != 32) return false;
  if (bmp.bmWidth != size) return false;
  const int height = (bmp.bmHeight < 0) ? -bmp.bmHeight : bmp.bmHeight;
  if (height != size) return false;

  BITMAPINFO bi = {};
  bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
  bi.bmiHeader.biWidth = size;
  bi.bmiHeader.biHeight = -size;  // 自顶向下
  bi.bmiHeader.biPlanes = 1;
  bi.bmiHeader.biBitCount = 32;
  bi.bmiHeader.biCompression = BI_RGB;

  std::vector<unsigned char> pixels(static_cast<std::size_t>(size) *
                                         static_cast<std::size_t>(size) * 4u,
                                     0u);
  HDC dc = CreateCompatibleDC(nullptr);
  if (dc == nullptr) return false;
  const int lines = GetDIBits(dc, info.hbmColor, 0, size, pixels.data(), &bi,
                              DIB_RGB_COLORS);
  DeleteDC(dc);
  if (lines != size) return false;

  const std::size_t count = static_cast<std::size_t>(size) * static_cast<std::size_t>(size);
  alpha_out->assign(count, 0u);
  for (std::size_t i = 0; i < count; ++i) {
    (*alpha_out)[i] = pixels[i * 4u + 3u];
  }
  return true;
}

// 统计 alpha 字节里不等于 0xFF 的个数。
int CountNotOpaque(const std::vector<unsigned char>& alpha) {
  int n = 0;
  for (unsigned char v : alpha) {
    if (v != 0xFF) ++n;
  }
  return n;
}

}  // namespace

// 用例 1：第二个守卫拿不到锁（命名互斥体已被占用），且失败必须给出可读原因。
// 附带覆盖两个缺陷类：
//   (a) 失败的 Acquire 必须**关掉**自己那份重复句柄——否则命名对象仍然存活，
//       第一个守卫释放后第二次获取仍会失败（ERROR_ALREADY_EXISTS）。
//   (c) 运行时占位图标必须逐像素 alpha = 0xFF（GDI 不写 alpha，缺省会整块透明）。
TEST_CASE(tray_second_acquire_fails_while_first_holds) {
  SingleInstanceGuard g1, g2;
  std::wstring err;

  // 第一个守卫必须拿到锁。
  CHECK(g1.Acquire(&err));
  CHECK(err.empty());

  // 第二个守卫必须失败（ERROR_ALREADY_EXISTS = 183）。
  CHECK(!g2.Acquire(&err));
  // 失败必须给出原因，且原因里带得上错误码。
  CHECK(!err.empty());
  CHECK(err.find(L"183") != std::wstring::npos);

  // 缺陷类 (a)：失败的 Acquire 若泄漏了重复句柄，命名互斥体对象就还活着，
  // 下面 g2.Acquire() 会再次拿到 ERROR_ALREADY_EXISTS 而失败 ⇒ 本断言变红。
  g1.Release();
  CHECK(g2.Acquire(&err));
  g2.Release();

  // 缺陷类 (c)：占位图标逐像素 alpha 必须是 0xFF。
  const int kIconSize = 32;
  HICON icon = CreateAppIcon(kIconSize);
  CHECK(icon != nullptr);
  if (icon != nullptr) {
    std::vector<unsigned char> alpha;
    const bool readable = ReadIconAlpha(icon, kIconSize, &alpha);
    CHECK(readable);
    if (readable) {
      CHECK_EQ(alpha.size(), static_cast<std::size_t>(kIconSize) *
                                  static_cast<std::size_t>(kIconSize));
      CHECK_EQ(CountNotOpaque(alpha), 0);
    }
    DestroyIcon(icon);
  }

  // 对照探针：同一套读回路径必须分得出 alpha=0x00（否则上面的断言是假绿）。
  HICON ref = MakeReferenceIcon(kIconSize, 0x00);
  CHECK(ref != nullptr);
  if (ref != nullptr) {
    std::vector<unsigned char> ref_alpha;
    const bool ref_readable = ReadIconAlpha(ref, kIconSize, &ref_alpha);
    CHECK(ref_readable);
    if (ref_readable) {
      CHECK(CountNotOpaque(ref_alpha) > 0);
    }
    DestroyIcon(ref);
  }
}

// 用例 2：释放后可再获取（证明不是永久占用）；Release 幂等；析构必须释放锁。
TEST_CASE(tray_acquire_succeeds_after_release) {
  SingleInstanceGuard g1, g2;
  std::wstring err;

  CHECK(g1.Acquire(&err));
  g1.Release();
  // 释放后可再获取（证明不是永久占用）。
  CHECK(g2.Acquire(&err));
  g2.Release();

  // 缺陷类 (b1)：Release 幂等——重复调用不得崩、不得误伤别人的锁。
  CHECK(g1.Acquire(&err));
  g1.Release();
  g1.Release();
  g1.Release();
  // 重复 Release 之后仍能拿到 ⇒ 状态没被搞坏。
  CHECK(g2.Acquire(&err));
  g2.Release();

  // 缺陷类 (b2)：析构必须释放锁——作用域结束的守卫把互斥体交还给下一个守卫。
  {
    SingleInstanceGuard scoped;
    std::wstring scoped_err;
    CHECK(scoped.Acquire(&scoped_err));
  }  // ← 析构在这里跑
  SingleInstanceGuard after;
  std::wstring after_err;
  CHECK(after.Acquire(&after_err));  // 析构没释放的话这里必失败
  after.Release();
}
