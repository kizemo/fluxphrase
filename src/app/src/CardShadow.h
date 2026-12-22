#pragma once

// M3c Task 4：卡片桌面投影（macOS 风格柔和投影）。
// 视觉权威规格：docs/design/ui-proposals-2026-12-05/a-cupertino.html
//   .win { box-shadow: 0 24px 60px rgba(20,20,40,.20), 0 2px 8px rgba(20,20,40,.08); }
//
// 路线：独立的 layered 阴影带（WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE |
//       WS_EX_TRANSPARENT），32 位预乘 alpha 经 UpdateLayeredWindow 合成。
//
// 为什么是「带」而不是一整块：验收门禁 m1-accept 的空闲工作集上限是 20 MB
// （基线 11.85 MB），一整块覆盖卡片矩形的阴影位图要 8.6 MB ⇒ 单独就顶穿门禁。
// 阴影只出现在卡片矩形之外（CSS 里阴影被不透明卡片盖住的部分本来看不见），
// 所以拆成「下 / 左 / 右」三条带即可，内存降到 ~2.4 MB。
//
// 投影形状 = 卡片圆角矩形整体下移 offset（CSS box-shadow 的纵向偏移）后做高斯模糊，
// 颜色 rgba(20,20,40)，两层叠加：大层 blur 60 / alpha .20，小层 blur 8 / alpha .08。
//
// 用法（每个卡片窗口自己挂钩；不用 comctl32 v6 的 SetWindowSubclass，
// 以免引入未清单化的 comctl32 v6 运行期依赖）：
//   1) 建窗后  shadow.Create(hwnd, 12);            // 12 = 圆角逻辑像素
//   2) WndProc 里
//        case WM_SHOWWINDOW: shadow.OnShow(wp != 0); break;
//        case fluxshadow::kShadowSyncMessage: shadow.Sync(true); break;
//        case WM_MOVE:
//        case WM_SIZE:       shadow.Sync();          break;
//        case WM_DESTROY:    shadow.Destroy();       break;

#include <windows.h>
#include <stdlib.h>

// M5 第四棒单变量判别开关：FLUXPHRASE_DROPSHADOW=1 时给窗口类加回系统方形阴影
// （CS_DROPSHADOW），用来验证「面板每轮显隐固定 +4.2 MB」是否来自系统阴影面本身。
// 默认（未设，或首字符为 '0'）= 只保留 fluxshadow::Shadow 自绘软阴影。
inline unsigned DropShadowClassStyle() {
  const wchar_t* v = _wgetenv(L"FLUXPHRASE_DROPSHADOW");
  return (v != nullptr && v[0] != L'0') ? static_cast<unsigned>(CS_DROPSHADOW) : 0u;
}

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

namespace fluxshadow {

// 卡片窗口收到本消息时调用 shadow.Sync(true) 来建/刷新阴影。
//
// 为什么不能同步建：WM_SHOWWINDOW 是在窗口「真正可见之前」派发的，
// 而阴影的高斯模糊是重活（三条带 + 3 次盒式模糊，实测 ~100ms）。
// 同步建 ⇒ ShowWindow 被阻塞 ~100ms，窗口「已创建但还没显示」的时间窗被拉长，
// 装机判据（找到窗口就立刻断言 visible）正好采到这一瞬 ⇒ 假红。
// 改成投递一条消息，等 ShowWindow 返回、窗口真的可见之后再建阴影。
inline constexpr UINT kShadowSyncMessage = WM_APP + 0x53;

inline int Scl(int logical, int dpi) {
  return dpi <= 0 ? logical : (logical * dpi + 48) / 96;
}

namespace detail {

// 窗口 DPI。
// 工程预定义 _WIN32_WINNT=0x0600 ⇒ SDK 不声明 GetDpiForWindow（Win10 1607+），
// 直接调用会报 C3861。因此动态取 user32 里的 GetDpiForWindow，取不到则退回
// 工程既有的 GetDeviceCaps(GetDC(nullptr), LOGPIXELSY) 口径（ManagerWindow::SystemDpi）。
inline int WindowDpi(HWND hwnd) {
  using GetDpiForWindowFn = UINT(WINAPI*)(HWND);
  static GetDpiForWindowFn fn = reinterpret_cast<GetDpiForWindowFn>(
      GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetDpiForWindow"));
  if (fn != nullptr && hwnd != nullptr) {
    const UINT dpi = fn(hwnd);
    if (dpi != 0) return static_cast<int>(dpi);
  }
  HDC dc = GetDC(nullptr);
  int dpi = 0;
  if (dc != nullptr) {
    dpi = GetDeviceCaps(dc, LOGPIXELSY);
    ReleaseDC(nullptr, dc);
  }
  return dpi > 0 ? dpi : 96;
}

// 圆角矩形内部判定（整数 SDF；硬边，与卡片自身 GDI RoundRect 的硬边一致）。
inline bool InsideRounded(int x, int y, int x0, int y0, int w, int h, int r) {
  const int left = x0;
  const int top = y0;
  const int right = x0 + w - 1;
  const int bottom = y0 + h - 1;
  int dx = 0;
  int dy = 0;
  if (x < left + r) dx = left + r - x;
  else if (x > right - r) dx = x - (right - r);
  if (y < top + r) dy = top + r - y;
  else if (y > bottom - r) dy = y - (bottom - r);
  if (dx == 0 && dy == 0) return true;
  return dx * dx + dy * dy <= r * r;
}

// 单次盒式模糊（H+V）。3 次盒式 ≈ 高斯，sigma ≈ sqrt(r^2 + r)。
inline void BoxPass(std::vector<unsigned char>& a, int w, int h, int r) {
  if (r <= 0) return;
  const int count = 2 * r + 1;
  std::vector<unsigned char> tmp(a.size(), 0);
  for (int y = 0; y < h; ++y) {
    const unsigned char* row = &a[(size_t)y * w];
    unsigned char* out = &tmp[(size_t)y * w];
    int sum = 0;
    for (int k = -r; k <= r; ++k) {
      if (k >= 0 && k < w) sum += row[k];
    }
    for (int x = 0; x < w; ++x) {
      out[x] = (unsigned char)((sum + count / 2) / count);
      const int add = x + r + 1;
      const int sub = x - r;
      if (add < w) sum += row[add];
      if (sub >= 0) sum -= row[sub];
    }
  }
  for (int x = 0; x < w; ++x) {
    int sum = 0;
    for (int k = -r; k <= r; ++k) {
      if (k >= 0 && k < h) sum += tmp[(size_t)k * w + x];
    }
    for (int y = 0; y < h; ++y) {
      a[(size_t)y * w + x] = (unsigned char)((sum + count / 2) / count);
      const int add = y + r + 1;
      const int sub = y - r;
      if (add < h) sum += tmp[(size_t)add * w + x];
      if (sub >= 0) sum -= tmp[(size_t)sub * w + x];
    }
  }
}

}  // namespace detail

class Shadow {
 public:
  ~Shadow() { Destroy(); }

  bool Create(HWND owner, int radius_logical) {
    if (owner == nullptr) return false;
    owner_ = owner;
    radius_ = radius_logical;
    dpi_ = detail::WindowDpi(owner);
    if (dpi_ == 0) dpi_ = 96;
    // 性能二分开关（仅实验用，正式发布不设）：FLUXPHRASE_NO_SHADOW=1 时不建阴影带，
    // 用于区分「阴影路径」与「区域/字体刷新路径」对工作集增长的贡献。
    wchar_t no_shadow[8] = {};
    if (GetEnvironmentVariableW(L"FLUXPHRASE_NO_SHADOW", no_shadow, 8) != 0) return true;
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = &Shadow::WndProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = kClass;
    RegisterClassExW(&wc);  // 已注册（ERROR_CLASS_ALREADY_EXISTS）时忽略
    for (int i = 0; i < 3; ++i) {
      strips_[i].hwnd = CreateWindowExW(
          WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT,
          kClass, L"", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, wc.hInstance, nullptr);
      if (strips_[i].hwnd == nullptr) return false;
    }
    return true;
  }

  // WM_SHOWWINDOW：卡片显示 ⇒ 阴影跟随显示；卡片隐藏 ⇒ 阴影必须跟着隐藏
  // （不能用 IsWindowVisible 判断：收到 WM_SHOWWINDOW(FALSE) 时卡片尚未真正隐藏）。
  //
  // 显示路径不直接建阴影，而是投递 kShadowSyncMessage：
  //   · WM_SHOWWINDOW(TRUE) 派发时 IsWindowVisible(owner_) 仍是 FALSE（实测 ONSHOW a=1 b=0），
  //     此时建阴影必须 force；但同步建会把 ShowWindow 阻塞 ~100ms（见 kShadowSyncMessage 注释）。
  //   · 投递后由卡片窗口在消息循环里回调 Sync(true)：那时窗口已可见，force 也仍然安全。
  void OnShow(bool showing) {
    want_visible_ = showing;
    if (!showing) {
      Hide();
      return;
    }
    ScheduleSync();
  }

  // 投递一次延迟同步（等窗口真的可见后再建阴影）。
  void ScheduleSync() {
    if (owner_ == nullptr) return;
    PostMessageW(owner_, kShadowSyncMessage, 0, 0);
  }

  // WM_MOVE / WM_SIZE / 显示态变化：跟随卡片位置与尺寸。
  // force=true 用于「刚被显示」这一路径：此时 IsWindowVisible 可能仍为 FALSE，
  // 但卡片确实要显示，阴影必须一起建出来。
  void Sync(bool force = false) {
    if (owner_ == nullptr || strips_[0].hwnd == nullptr) return;
    // 卡片还没显示过 / 已经隐藏 ⇒ 阴影必须跟着藏（不依赖 force）。
    if (!want_visible_) {
      Hide();
      return;
    }
    const bool vis = IsWindowVisible(owner_) != FALSE;
    RECT rc{};
    if (!GetWindowRect(owner_, &rc)) return;
    const int w = rc.right - rc.left;
    const int h = rc.bottom - rc.top;
    if (!force && !vis) {
      Hide();
      return;
    }
    if (w <= 0 || h <= 0) return;
    int dpi = detail::WindowDpi(owner_);
    if (dpi == 0) dpi = 96;
    if (dpi != dpi_ || w != card_w_ || h != card_h_) {
      Rebuild(rc, dpi);
    } else {
      // 尺寸/DPI 没变但窗口移动了 ⇒ 阴影必须整体平移（alpha 场是相对卡片的，
      // 位图内容不变，只改三条带的屏幕位置）。
      const int dx = rc.left - card_left_;
      const int dy = rc.top - card_top_;
      if (dx != 0 || dy != 0) {
        for (int i = 0; i < kStripCount; ++i) {
          strips_[i].x += dx;
          strips_[i].y += dy;
        }
        card_left_ = rc.left;
        card_top_ = rc.top;
      }
    }
    if (strips_[0].pixels.empty()) return;
    for (int i = 0; i < 3; ++i) {
      ShowWindow(strips_[i].hwnd, SW_SHOWNA);
      // 插到卡片之后（z 序里位于卡片下方）。阴影带完全在卡片矩形之外，
      // 即便 z 序意外翻转也压不到卡片本体。
      // 顺带把窗口矩形摆到阴影带该在的位置：UpdateLayeredWindow 只负责把
      // 层内容按绝对屏幕坐标贴上去，不会改写窗口自己的矩形；矩形不同步的话
      // HWND 的 GetWindowRect 仍是 0,0,0,0，自动化/命中测试会看到空窗口。
      SetWindowPos(strips_[i].hwnd, owner_, strips_[i].x, strips_[i].y, strips_[i].w,
                   strips_[i].h, SWP_NOACTIVATE | SWP_NOOWNERZORDER);
      Apply(strips_[i], strips_[i].x, strips_[i].y);
    }
  }

  void Destroy() {
    want_visible_ = false;
    for (int i = 0; i < 3; ++i) {
      ReleaseStripCache(strips_[i]);
      if (strips_[i].hwnd != nullptr) {
        DestroyWindow(strips_[i].hwnd);
        strips_[i].hwnd = nullptr;
      }
      strips_[i].pixels.clear();
    }
    card_w_ = 0;
    card_h_ = 0;
  }

 private:
  static constexpr wchar_t kClass[] = L"FluxPhraseCardShadow";
  static constexpr int kStripCount = 3;  // 0=下 1=左 2=右

  struct Strip {
    HWND hwnd = nullptr;
    int x = 0;
    int y = 0;
    int w = 0;
    int h = 0;
    std::vector<unsigned int> pixels;  // 预乘 ARGB（BGRA 内存序）
    // M5 内存：DIB / memDC 跨次同步复用（尺寸不变就不重建），避免每次显隐都新分配再释放。
    HDC mem = nullptr;
    HBITMAP bmp = nullptr;
    HGDIOBJ old_bmp = nullptr;
    void* bits = nullptr;
    int cached_w = 0;
    int cached_h = 0;
  };

  static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
      case WM_NCHITTEST:
        return HTTRANSPARENT;  // 阴影不接收鼠标
      case WM_ERASEBKGND:
        return 1;
      case WM_PAINT: {
        PAINTSTRUCT ps{};
        if (BeginPaint(hwnd, &ps)) EndPaint(hwnd, &ps);
        return 0;
      }
      default:
        break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
  }

  void Hide() {
    for (int i = 0; i < kStripCount; ++i) {
      if (strips_[i].hwnd != nullptr) {
        // 分层窗口被隐藏后，它覆盖的屏幕区域不会自动重画 ⇒ 屏幕会留下「残影」
        // （用户报的：关闭面板后屏幕右侧/下部残留阴影；左侧那条带在屏外看不见）。
        // 隐藏前记住矩形，隐藏后主动让桌面重画这块区域，把残影擦掉。
        RECT rc{};
        const bool has_rect = GetWindowRect(strips_[i].hwnd, &rc) != FALSE;
        ShowWindow(strips_[i].hwnd, SW_HIDE);
        if (has_rect) RepaintScreenRect(rc);
      }
    }
  }

  // 让桌面重画指定矩形（擦掉分层窗口隐藏后留下的残影）。
  static void RepaintScreenRect(const RECT& rc) {
    if (rc.right <= rc.left || rc.bottom <= rc.top) return;
    HWND desk = GetDesktopWindow();
    if (desk == nullptr) return;
    InvalidateRect(desk, &rc, TRUE);
    RedrawWindow(desk, &rc, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_UPDATENOW);
  }

  void Rebuild(const RECT& card, int dpi) {
    dpi_ = dpi;
    card_left_ = card.left;
    card_top_ = card.top;
    card_w_ = card.right - card.left;
    card_h_ = card.bottom - card.top;
    const int radius = Scl(radius_, dpi);
    const int offset_big = Scl(24, dpi);   // CSS box-shadow 纵向偏移 24px
    const int offset_small = Scl(2, dpi);  // CSS 第二层偏移 2px
    const int sigma_big = Scl(30, dpi);    // CSS blur 60px ⇒ sigma 30px
    const int sigma_small = Scl(4, dpi);   // CSS blur 8px  ⇒ sigma 4px
    const int r_big = std::max(1, sigma_big - 1);
    const int r_small = std::max(1, sigma_small - 1);
    const int spread = 3 * sigma_big;      // 模糊扩散半径

    Strip& bottom = strips_[0];
    bottom.x = card.left - spread;
    bottom.y = card.bottom;
    bottom.w = card_w_ + 2 * spread;
    bottom.h = offset_big + spread;

    Strip& left = strips_[1];
    left.x = card.left - spread;
    left.y = card.top;
    left.w = spread;
    left.h = card_h_;

    Strip& right = strips_[2];
    right.x = card.right;
    right.y = card.top;
    right.w = spread;
    right.h = card_h_;

    for (int i = 0; i < kStripCount; ++i) {
      BuildStrip(strips_[i], card, radius, offset_big, offset_small, sigma_big, r_big, r_small);
    }
  }

  static void ReleaseStripCache(Strip& strip) {
    if (strip.mem != nullptr) {
      if (strip.bmp != nullptr && strip.old_bmp != nullptr) {
        SelectObject(strip.mem, strip.old_bmp);
        strip.old_bmp = nullptr;
      }
      DeleteDC(strip.mem);
      strip.mem = nullptr;
    }
    if (strip.bmp != nullptr) {
      DeleteObject(strip.bmp);
      strip.bmp = nullptr;
    }
    strip.bits = nullptr;
    strip.cached_w = 0;
    strip.cached_h = 0;
  }

  void BuildStrip(Strip& strip, const RECT& card, int radius, int offset_big, int offset_small,
                  int sigma_big, int r_big, int r_small) {
    // 模糊核要跨过带的边界 ⇒ 先在扩展区上算掩码，模糊后再裁回带内。
    const int pad = 3 * sigma_big;
    const int ew = strip.w + 2 * pad;
    const int eh = strip.h + 2 * pad;
    const size_t count = (size_t)ew * eh;
    std::vector<unsigned char> mask_big(count, 0);
    std::vector<unsigned char> mask_small(count, 0);
    for (int y = 0; y < eh; ++y) {
      const int sy = strip.y - pad + y;
      for (int x = 0; x < ew; ++x) {
        const int sx = strip.x - pad + x;
        const size_t i = (size_t)y * ew + x;
        if (detail::InsideRounded(sx, sy, card.left, card.top + offset_big, card_w_, card_h_,
                                  radius)) {
          mask_big[i] = 255;
        }
        if (detail::InsideRounded(sx, sy, card.left, card.top + offset_small, card_w_, card_h_,
                                  radius)) {
          mask_small[i] = 255;
        }
      }
    }
    for (int pass = 0; pass < 3; ++pass) detail::BoxPass(mask_big, ew, eh, r_big);
    for (int pass = 0; pass < 3; ++pass) detail::BoxPass(mask_small, ew, eh, r_small);

    strip.pixels.assign((size_t)strip.w * strip.h, 0);
    for (int y = 0; y < strip.h; ++y) {
      for (int x = 0; x < strip.w; ++x) {
        const size_t src = (size_t)(y + pad) * ew + (x + pad);
        const int a_big = mask_big[src] * 51 / 255;    // rgba(20,20,40,.20)
        const int a_small = mask_small[src] * 20 / 255;  // rgba(20,20,40,.08)
        const int alpha = a_big + a_small - (a_big * a_small) / 255;
        if (alpha <= 0) continue;
        const unsigned int r = (unsigned int)(20 * alpha / 255);
        const unsigned int g = r;
        const unsigned int b = (unsigned int)(40 * alpha / 255);
        strip.pixels[(size_t)y * strip.w + x] = ((unsigned int)alpha << 24) | (b << 16) | (g << 8) | r;
      }
    }
  }

  void Apply(Strip& strip, int x, int y) {
    if (strip.hwnd == nullptr || strip.pixels.empty()) return;
    // M5 内存：同尺寸复用 memDC + DIB（只重写像素），不再每次新建/销毁。
    if (strip.mem == nullptr || strip.bmp == nullptr || strip.bits == nullptr ||
        strip.cached_w != strip.w || strip.cached_h != strip.h) {
      ReleaseStripCache(strip);
      HDC screen0 = GetDC(nullptr);
      if (screen0 == nullptr) return;
      BITMAPINFO bi{};
      bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
      bi.bmiHeader.biWidth = strip.w;
      bi.bmiHeader.biHeight = -strip.h;  // 自上而下
      bi.bmiHeader.biPlanes = 1;
      bi.bmiHeader.biBitCount = 32;
      bi.bmiHeader.biCompression = BI_RGB;
      strip.mem = CreateCompatibleDC(screen0);
      if (strip.mem != nullptr) {
        strip.bmp = CreateDIBSection(strip.mem, &bi, DIB_RGB_COLORS, &strip.bits, nullptr, 0);
        if (strip.bmp != nullptr) strip.old_bmp = SelectObject(strip.mem, strip.bmp);
        if (strip.bmp == nullptr || strip.bits == nullptr) ReleaseStripCache(strip);
      }
      ReleaseDC(nullptr, screen0);
      if (strip.mem == nullptr || strip.bmp == nullptr || strip.bits == nullptr) return;
      strip.cached_w = strip.w;
      strip.cached_h = strip.h;
    }
    HDC screen = GetDC(nullptr);
    if (screen == nullptr) return;
    std::memcpy(strip.bits, strip.pixels.data(), (size_t)strip.w * strip.h * 4);
    POINT dst{x, y};
    SIZE size{strip.w, strip.h};
    POINT src{0, 0};
    BLENDFUNCTION blend{};
    blend.BlendOp = AC_SRC_OVER;
    blend.SourceConstantAlpha = 255;
    blend.AlphaFormat = AC_SRC_ALPHA;
    UpdateLayeredWindow(strip.hwnd, screen, &dst, &size, strip.mem, &src, 0, &blend, ULW_ALPHA);
    ReleaseDC(nullptr, screen);
  }

  HWND owner_ = nullptr;
  int radius_ = 12;
  int dpi_ = 96;
  int card_left_ = 0;
  int card_top_ = 0;
  int card_w_ = 0;
  int card_h_ = 0;
  bool want_visible_ = false;  // 卡片「应该可见」的状态（WM_SHOWWINDOW 驱动）
  Strip strips_[kStripCount];
};

}  // namespace fluxshadow
