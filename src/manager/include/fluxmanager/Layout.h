#pragma once

// 纯逻辑布局：不引入 windows.h，供测试工程与 app 共用。
// 所有矩形为客户端坐标（像素），left/top/right/bottom 半开区间语义。

namespace fluxmanager {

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
  int padding = 8;         // 客户区四周留白；gap 与之一致
  int gap = 8;             // 控件间距
  int search_height = 28;  // 搜索框高度
  int status_height = 24;  // 状态栏高度
  int row_height = 20;     // 列表行高 / 空态标签最小高
  int tree_min_width = 160;
  int list_min_width = 120;
  int font_height = -12;   // 负值 = 字符高（CreateFontW 约定）
};

struct ManagerLayout {
  UiRect search;
  UiRect tree;
  UiRect list;
  UiRect status;
  UiRect empty_label;
};

// padding 8/12/16 @96/120/144 dpi 线性取整；其余度量按 dpi/96 缩放。
UiMetrics MetricsForDpi(int dpi);

// 保证各矩形落在客户区内、树与列表不重叠；最小尺寸下仍给出正宽矩形。
ManagerLayout ComputeLayout(int client_w, int client_h, const UiMetrics& m);

}  // namespace fluxmanager
