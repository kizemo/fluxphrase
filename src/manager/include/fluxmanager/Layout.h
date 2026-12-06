#pragma once

// 纯逻辑布局：不引入 windows.h，供测试工程与 app 共用。
// 所有矩形为客户端坐标（像素），left/top/right/bottom 半开区间语义。
// M3 Cupertino（方案 A）：toolbar 顶条 + 侧栏 + 底栏几何，
// 权威规格 docs/design/ui-proposals-2026-12-05/a-cupertino.html。

namespace fluxmanager {

// 管理器窗口默认尺寸（逻辑 px@96dpi）。
// M3 收窄版：比初版 780×540 更紧凑，左右两栏同步收窄。
constexpr int kManagerDefaultWidth = 660;
constexpr int kManagerDefaultHeight = 540;

struct UiRect {
  int left = 0;
  int top = 0;
  int right = 0;
  int bottom = 0;

  int width() const { return right - left; }
  int height() const { return bottom - top; }
};

struct UiMetrics {
  int dpi = 96;
  int toolbar_height = 52;
  int toolbar_padding = 14;
  int toolbar_gap = 10;
  int search_width = 260;
  int search_height = 30;
  int button_height = 30;
  int button_gap = 8;
  int settings_width = 30;
  int new_width = 76;
  int sidebar_width = 150;
  int sidebar_padding = 8;
  int sidebar_header = 24;
  int bottom_height = 34;
  int bottom_padding = 14;
  int list_row_height = 56;
  int list_min_width = 110;
  int tree_min_width = 90;
  int sidebar_add_size = 18;  // 侧栏「分类」头右端的「+」按钮边长
};

struct ManagerLayout {
  UiRect toolbar;
  UiRect search;
  UiRect settings_button;
  UiRect new_button;
  UiRect sidebar;
  UiRect sidebar_add;  // 侧栏「分类」头右侧的「+」按钮
  UiRect tree;
  UiRect list;
  UiRect status;
  UiRect empty_label;
};

// 全部度量按 dpi/96 缩放（四舍五入到整像素）。
UiMetrics MetricsForDpi(int dpi);

// 保证各矩形落在客户区内、树与列表不重叠；最小尺寸下仍给出正宽矩形。
ManagerLayout ComputeLayout(int client_w, int client_h, const UiMetrics& m);

}  // namespace fluxmanager
