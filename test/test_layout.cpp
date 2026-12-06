#include <cstdlib>

#include "fluxmanager/Layout.h"
#include "harness.h"

TEST_CASE(layout_stays_inside_client) {
  const auto m = fluxmanager::MetricsForDpi(96);
  const auto l = fluxmanager::ComputeLayout(900, 600, m);
  CHECK(l.toolbar.left == 0 && l.toolbar.top == 0);
  CHECK(l.toolbar.right == 900 && l.toolbar.bottom == m.toolbar_height);
  CHECK(l.search.left >= m.toolbar_padding);
  CHECK(l.search.right <= l.settings_button.left);      // 搜索与按钮不重叠
  CHECK(l.settings_button.right <= l.new_button.left);
  CHECK(l.new_button.right <= 900 - m.toolbar_padding);
  CHECK(l.sidebar.top == l.toolbar.bottom);
  CHECK(l.tree.right <= l.list.left);                   // 不重叠
  CHECK(l.list.right <= 900);
  CHECK(l.list.bottom <= l.status.top);
  CHECK(l.status.bottom <= 600);
}

TEST_CASE(layout_min_size_keeps_positive_rects) {
  const auto m = fluxmanager::MetricsForDpi(96);
  const auto l = fluxmanager::ComputeLayout(320, 200, m);
  CHECK(l.list.right > l.list.left);
  CHECK(l.tree.right > l.tree.left);
  CHECK(l.empty_label.right > l.empty_label.left);
  CHECK(l.search.right > l.search.left);
  CHECK(l.toolbar.bottom > l.toolbar.top);
}

TEST_CASE(layout_scales_with_dpi) {
  const auto a = fluxmanager::MetricsForDpi(96);
  const auto b = fluxmanager::MetricsForDpi(144);
  CHECK(b.toolbar_height > a.toolbar_height);
  CHECK(b.search_height > a.search_height);
  CHECK(b.bottom_height > a.bottom_height);
  CHECK(b.list_row_height > a.list_row_height);
  CHECK(b.sidebar_width > a.sidebar_width);
}

TEST_CASE(layout_empty_label_centered_in_list) {
  const auto m = fluxmanager::MetricsForDpi(96);
  const auto l = fluxmanager::ComputeLayout(800, 500, m);
  const int list_center = (l.list.left + l.list.right) / 2;
  const int label_center = (l.empty_label.left + l.empty_label.right) / 2;
  CHECK(std::abs(list_center - label_center) <= 2);
}

TEST_CASE(layout_default_width_splits_sidebar_and_list) {
  const auto m = fluxmanager::MetricsForDpi(96);
  const auto l = fluxmanager::ComputeLayout(fluxmanager::kManagerDefaultWidth,
                                            fluxmanager::kManagerDefaultHeight, m);
  CHECK(m.sidebar_width == 150);                    // 左栏（侧栏）收窄
  CHECK(l.sidebar.right == 150);
  CHECK(l.list.left == 150);
  CHECK(l.list.right == fluxmanager::kManagerDefaultWidth);
  CHECK(l.list.width() == fluxmanager::kManagerDefaultWidth - 150);  // 右栏同步收窄
  CHECK(fluxmanager::kManagerDefaultWidth < 780);  // 整体比初版 780 窄
}
