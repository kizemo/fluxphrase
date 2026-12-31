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
  m.toolbar_height = Scale(52, dpi);
  m.toolbar_padding = Scale(14, dpi);
  m.toolbar_gap = Scale(10, dpi);
  m.search_width = Scale(260, dpi);
  m.search_height = Scale(30, dpi);
  m.button_height = Scale(30, dpi);
  m.button_gap = Scale(8, dpi);
  m.settings_width = Scale(30, dpi);
  m.new_width = Scale(76, dpi);
  m.sidebar_width = Scale(150, dpi);
  m.sidebar_padding = Scale(8, dpi);
  m.sidebar_header = Scale(8, dpi);  // 侧栏顶部留白（不再有「分类」标题行）
  m.bottom_height = Scale(34, dpi);
  m.bottom_padding = Scale(14, dpi);
  // Task 19：列表行去掉「N 字」副文本后只留单行正文，行高由 56 收到 40（约 9+19+10）。
  m.list_row_height = Scale(40, dpi);
  m.list_min_width = Scale(110, dpi);
  m.tree_min_width = Scale(90, dpi);
  m.sidebar_add_size = Scale(18, dpi);
  return m;
}

ManagerLayout ComputeLayout(int client_w, int client_h, const UiMetrics& m) {
  const int w = std::max(0, client_w);
  const int h = std::max(0, client_h);
  ManagerLayout l;

  // toolbar 顶条。
  l.toolbar.left = 0;
  l.toolbar.top = 0;
  l.toolbar.right = w;
  l.toolbar.bottom = std::min(h, std::max(0, m.toolbar_height));

  const int pad = std::max(0, m.toolbar_padding);
  const int btn_h = std::max(0, m.button_height);
  const int btn_top = std::max(0, (l.toolbar.bottom - btn_h) / 2);

  // 新建按钮右对齐；设置按钮在其左。
  l.new_button.right = std::max(0, w - pad);
  l.new_button.left = std::max(0, l.new_button.right - std::max(0, m.new_width));
  l.new_button.top = btn_top;
  l.new_button.bottom = std::min(l.toolbar.bottom, btn_top + btn_h);

  l.settings_button.right = std::max(0, l.new_button.left - std::max(0, m.button_gap));
  l.settings_button.left = std::max(0, l.settings_button.right - std::max(0, m.settings_width));
  l.settings_button.top = btn_top;
  l.settings_button.bottom = l.new_button.bottom;

  // 左上角品牌标识（logo 生成的 exe 图标）占位：搜索框左缘让出「图标宽 + 间距」。
  // 尺寸与 ManagerWindow::PaintChrome 画图标处同源，改一处必须同步改另一处。
  const int brand_size = Scale(20, m.dpi);
  const int brand_gap = Scale(10, m.dpi);
  const int search_left = std::min(std::max(0, pad) + brand_size + brand_gap, w);

  // 搜索框左起（品牌位之后），宽夹正，右界不越过设置按钮。
  const int search_h = std::max(0, m.search_height);
  const int search_top = std::max(0, (l.toolbar.bottom - search_h) / 2);
  const int avail = l.settings_button.left - std::max(0, m.toolbar_gap) - search_left;
  const int search_w = std::max(0, std::min(std::max(0, m.search_width), avail));
  l.search.left = search_left;
  l.search.right = std::min(w, l.search.left + search_w);
  l.search.top = search_top;
  l.search.bottom = std::min(l.toolbar.bottom, search_top + search_h);

  // 底栏。
  l.status.left = 0;
  l.status.right = w;
  l.status.bottom = h;
  l.status.top = std::max(l.toolbar.bottom, h - std::max(0, m.bottom_height));

  // 侧栏：宽 clamp(sidebar_width, tree_min, w - list_min)。
  const int side_w = std::max(std::max(0, m.tree_min_width),
                              std::min(std::max(0, m.sidebar_width),
                                       std::max(0, w - std::max(0, m.list_min_width))));
  l.sidebar.left = 0;
  l.sidebar.top = l.toolbar.bottom;
  l.sidebar.right = std::min(w, side_w);
  l.sidebar.bottom = std::max(l.sidebar.top, l.status.top);

  // 树：侧栏内缩左 2 / 右 8，顶＝侧栏顶 + 顶部留白（标题已移除，分类直接从侧栏顶开始）。
  // Task 19：左缘由 6 收到 2（原生树文字左起随之落到 ≈18，与 a-cupertino.html 的 .cat 文字左缘一致），
  //           右缘由 6 放到 8，整行选中条不贴侧栏右缘线。
  // 2026-12-31（1.5.0）：左缘再放 8（2 → 10）——第一行「全部短语」贴着侧栏左缘显得拥挤；
  //           放出的 8px 正好当分类切换滑动指示器的槽（见 ManagerWindow::UpdateIndicator）。
  // 2026-12-31（1.6.0）：用户反馈仍嫌挤 ⇒ 左缘再放 10（10 → 20）。指示器胶囊改为紧贴
  //           tree.left（不再是窗口最左缘），否则宽出的留白会把滑块孤立在边上。
  // 2026-12-31（1.6.1）：用户重装 1.6.0 后仍反馈「没有变化、仍然紧贴」⇒ 左缘再放 12（20 → 32）。
  //           1.6.0 实测（168dpi）：胶囊左缘 21px、树文字左缘 ≈40px，相对窗口左缘确实偏小，
  //           10 → 20 的幅度不足以形成「呼吸感」。现在文字左缘 ≈60px、胶囊左缘 ≈42px。
  const int inset_l = Scale(32, m.dpi);
  const int inset_r = Scale(8, m.dpi);
  l.tree.left = std::min(l.sidebar.right, l.sidebar.left + inset_l);
  l.tree.right = std::max(l.tree.left, l.sidebar.right - inset_r);
  l.tree.top = std::min(l.sidebar.bottom, l.sidebar.top + std::max(0, m.sidebar_header));

  // 侧栏「+」：标题行移除后落到侧栏右下角（树尾之下），右缘对齐树整行选中条右缘。
  // 「+」必须是真控件才能点击；树底要让出一行，避免压住最后一个分类。
  const int add_size = std::max(0, m.sidebar_add_size);
  const int add_pad = Scale(6, m.dpi);
  l.sidebar_add.bottom = std::max(l.sidebar.top, l.sidebar.bottom - add_pad);
  l.sidebar_add.top = std::max(l.sidebar.top, l.sidebar_add.bottom - add_size);
  l.sidebar_add.right = std::max(l.sidebar.left, l.tree.right);
  l.sidebar_add.left = std::max(l.sidebar.left, l.sidebar_add.right - add_size);
  l.tree.bottom = std::max(l.tree.top, std::min(l.sidebar.bottom, l.sidebar_add.top - add_pad));

  // 列表：侧栏右 → 客户区右，toolbar 下 → 底栏上。
  l.list.left = std::min(w, l.sidebar.right);
  l.list.top = l.toolbar.bottom;
  l.list.right = w;
  l.list.bottom = std::max(l.list.top, l.status.top);

  // 空态标签居中于列表。
  const int list_w = std::max(0, l.list.width());
  const int list_h = std::max(0, l.list.height());
  const int label_w = std::min(list_w, Scale(320, m.dpi));
  const int label_h = std::min(list_h, std::max(m.list_row_height, m.search_height));
  l.empty_label.left = l.list.left + (list_w - label_w) / 2;
  l.empty_label.right = l.empty_label.left + label_w;
  l.empty_label.top = l.list.top + (list_h - label_h) / 2;
  l.empty_label.bottom = l.empty_label.top + label_h;
  return l;
}

}  // namespace fluxmanager
