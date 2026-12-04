#include "fluxmanager/Layout.h"

#include <algorithm>

namespace fluxmanager {

namespace {

int Scale(int value, int dpi) {
  if (dpi <= 0) dpi = 96;
  return (value * dpi + 48) / 96;  // 四舍五入到整像素
}

}  // namespace

UiMetrics MetricsForDpi(int dpi) {
  if (dpi <= 0) dpi = 96;
  UiMetrics m;
  m.dpi = dpi;
  // 8/12/16 @96/120/144：斜率 8/48 = 1/6，线性取整。
  m.padding = std::max(2, 8 + (dpi - 96) / 6);
  m.gap = m.padding;
  m.search_height = Scale(28, dpi);
  m.status_height = Scale(24, dpi);
  m.row_height = Scale(20, dpi);
  m.tree_min_width = Scale(160, dpi);
  m.list_min_width = Scale(120, dpi);
  m.font_height = -Scale(12, dpi);
  return m;
}

ManagerLayout ComputeLayout(int client_w, int client_h, const UiMetrics& m) {
  const int w = std::max(0, client_w);
  const int h = std::max(0, client_h);
  const int pad = std::max(0, m.padding);
  const int gap = std::max(0, m.gap);

  ManagerLayout l;

  const int content_left = std::min(pad, w);
  const int content_right = std::max(content_left, w - pad);

  // 顶部搜索框：横跨内容区。
  l.search.left = content_left;
  l.search.right = content_right;
  l.search.top = std::min(pad, h);
  l.search.bottom = std::min(h, l.search.top + std::max(0, m.search_height));

  // 底部状态栏：整条横跨，始终在搜索框之下。
  l.status.left = 0;
  l.status.right = w;
  l.status.bottom = h;
  l.status.top = std::max(l.search.bottom, h - std::max(0, m.status_height));

  const int area_top = std::min(h, l.search.bottom + gap);
  const int area_bottom = std::max(area_top, l.status.top - gap);

  // 树宽：max(树最小宽, 客户区 28%)，但必须给列表留出最小宽 + 间距。
  const int desired_tree = w * 28 / 100;
  int tree_right = content_left + std::max(std::max(0, m.tree_min_width), desired_tree);
  tree_right = std::min(tree_right, content_right - gap - std::max(0, m.list_min_width));
  tree_right = std::max(content_left, tree_right);

  l.tree.left = content_left;
  l.tree.top = area_top;
  l.tree.right = tree_right;
  l.tree.bottom = area_bottom;

  l.list.left = std::min(content_right, l.tree.right + gap);
  l.list.top = area_top;
  l.list.right = content_right;
  l.list.bottom = area_bottom;

  // 空态标签：水平居中于列表，宽取 min(列表宽, 320 逻辑像素)，垂直居中。
  const int list_w = std::max(0, l.list.width());
  const int list_h = std::max(0, l.list.height());
  const int label_w = std::min(list_w, Scale(320, m.dpi));
  const int label_h = std::min(list_h, std::max(m.row_height, m.search_height));
  l.empty_label.left = l.list.left + (list_w - label_w) / 2;
  l.empty_label.right = l.empty_label.left + label_w;
  l.empty_label.top = l.list.top + (list_h - label_h) / 2;
  l.empty_label.bottom = l.empty_label.top + label_h;
  return l;
}

}  // namespace fluxmanager
