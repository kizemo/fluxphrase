#include <cstdlib>

#include "fluxmanager/Layout.h"
#include "harness.h"

TEST_CASE(layout_stays_inside_client) {
  const auto m = fluxmanager::MetricsForDpi(96);
  const auto l = fluxmanager::ComputeLayout(900, 600, m);
  CHECK(l.search.left >= m.padding && l.search.right <= 900 - m.padding);
  CHECK(l.tree.right <= l.list.left);          // 不重叠
  CHECK(l.list.right <= 900 - m.padding);
  CHECK(l.list.bottom <= l.status.top);
  CHECK(l.status.bottom <= 600);
}

TEST_CASE(layout_min_size_keeps_positive_rects) {
  const auto m = fluxmanager::MetricsForDpi(96);
  const auto l = fluxmanager::ComputeLayout(320, 200, m);
  CHECK(l.list.right > l.list.left);
  CHECK(l.tree.right > l.tree.left);
  CHECK(l.empty_label.right > l.empty_label.left);
}

TEST_CASE(layout_scales_with_dpi) {
  const auto a = fluxmanager::MetricsForDpi(96);
  const auto b = fluxmanager::MetricsForDpi(144);
  CHECK(b.search_height > a.search_height);
  CHECK(b.padding > a.padding);
  CHECK(b.row_height > a.row_height);
}

TEST_CASE(layout_empty_label_centered_in_list) {
  const auto m = fluxmanager::MetricsForDpi(96);
  const auto l = fluxmanager::ComputeLayout(800, 500, m);
  const int list_center = (l.list.left + l.list.right) / 2;
  const int label_center = (l.empty_label.left + l.empty_label.right) / 2;
  CHECK(std::abs(list_center - label_center) <= 2);
}
