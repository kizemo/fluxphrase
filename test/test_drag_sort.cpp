#include "harness.h"

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "../src/app/src/DragSort.h"

// DragSort 纯函数层的表驱动单测（Task 6）。
// 纪律：这些判据不得依赖 HWND 才能跑通（Step3 第 3 条），因此只测纯函数；
// 每个分支都给「好样本 + 坏样本」各一次（约束 3）。

namespace {

using fluxphrase::app::DecideDrag;
using fluxphrase::app::DragAction;
using fluxphrase::app::ListHitProbe;
using fluxphrase::app::SortKey;

typedef std::vector<int64_t> Ids;

bool Eq(const Ids& a, const Ids& b) { return a == b; }

Ids Keys(std::initializer_list<std::pair<int64_t, int>> pairs) {
  std::vector<SortKey> keys;
  for (const auto& p : pairs) {
    SortKey k;
    k.id = p.first;
    k.sort = p.second;
    keys.push_back(k);
  }
  return fluxphrase::app::OrderIdsByDisplay(keys);
}

}  // namespace

TEST_CASE(dragsort_order_ids_by_display_sorts_by_sort_then_id) {
  // 好样本：sort 升序，同 sort 按 id 升序（与 phrase-core 显示序一致）。
  CHECK(Eq(Keys({{7, 2}, {5, 1}, {6, 1}, {8, 0}}), Ids{8, 5, 6, 7}));
  // 坏样本 (a)：同 sort 且输入按 id **降序**给出 ⇒ 强制 id tiebreak，与实现是否稳定无关。
  // 变异靶 M-F5（摘掉比较器的 a.id < b.id）后此处必红：等价元素不交换 ⇒ 输出仍是 6,5。
  CHECK(Eq(Keys({{6, 1}, {5, 1}}), Ids{5, 6}));
  // 坏样本 (b)：40 个元素（> MSVC std::sort 的 32 元素插入排序阈值）且输入完全乱序，
  // 5 组同 sort 内部均按 id 降序进入 ⇒ 消除「实现恰好稳定」的侥幸。
  std::vector<SortKey> many;
  for (int64_t id = 40; id >= 1; --id) {
    SortKey k;
    k.id = id;
    k.sort = static_cast<int>((id - 1) % 5) + 1;
    many.push_back(k);
  }
  const Ids shuffled = fluxphrase::app::OrderIdsByDisplay(many);
  const Ids expected{1, 6, 11, 16, 21, 26, 31, 36, 2, 7, 12, 17, 22, 27, 32, 37,
                     3, 8, 13, 18, 23, 28, 33, 38, 4, 9, 14, 19, 24, 29, 34, 39,
                     5, 10, 15, 20, 25, 30, 35, 40};
  CHECK(Eq(shuffled, expected));
  CHECK_EQ(shuffled.size(), many.size());
  // 坏样本：空输入得到空序列，不崩不脏。
  CHECK(Eq(Keys({}), Ids{}));
  CHECK(Eq(fluxphrase::app::OrderIdsByDisplay(std::vector<SortKey>()), Ids{}));
}

TEST_CASE(dragsort_index_of_id_finds_member_and_rejects_foreign) {
  const Ids ids{11, 12, 13};
  CHECK_EQ(fluxphrase::app::IndexOfId(ids, 11), 0);  // 好样本
  CHECK_EQ(fluxphrase::app::IndexOfId(ids, 13), 2);
  CHECK_EQ(fluxphrase::app::IndexOfId(ids, 99), -1);  // 坏样本：不在 scope 内
  CHECK_EQ(fluxphrase::app::IndexOfId(Ids{}, 11), -1);
}

TEST_CASE(dragsort_row_insert_index_splits_at_row_midline) {
  // 好样本：中线及以上 = 插到该行之前；中线以下 = 之后。
  CHECK_EQ(fluxphrase::app::RowInsertIndex(2, 100, 100, 120), 2);
  CHECK_EQ(fluxphrase::app::RowInsertIndex(2, 110, 100, 120), 2);
  CHECK_EQ(fluxphrase::app::RowInsertIndex(2, 111, 100, 120), 3);
  CHECK_EQ(fluxphrase::app::RowInsertIndex(0, 9, 0, 20), 0);
  // 坏样本：未命中行（hit_index < 0）没有落点。
  CHECK_EQ(fluxphrase::app::RowInsertIndex(-1, 105, 100, 120), -1);
}

TEST_CASE(dragsort_clamp_insert_index_snaps_to_tail_only_inside_bounds) {
  // 好样本：界内 + 落在最后一行之上 → 追加到 total。
  CHECK_EQ(fluxphrase::app::ClampInsertIndex(true, true, 3), 3);
  // 坏样本：界外，或没有吸附到尾部 → 取消。
  CHECK_EQ(fluxphrase::app::ClampInsertIndex(false, true, 3), -1);
  CHECK_EQ(fluxphrase::app::ClampInsertIndex(true, false, 3), -1);
  CHECK_EQ(fluxphrase::app::ClampInsertIndex(true, true, 0), -1);  // 空 scope
}

TEST_CASE(dragsort_resolve_list_insert_index_prefers_row_then_tail) {
  ListHitProbe on_row;
  on_row.hit_index = 1;
  on_row.row_top = 20;
  on_row.row_bottom = 40;
  on_row.inside_bounds = true;
  on_row.below_last_row = true;  // 命中行时该标志不得参与判定
  // 好样本：命中行 → 按行中线判定，忽略尾部吸附。
  CHECK_EQ(fluxphrase::app::ResolveListInsertIndex(on_row, 35, 3), 2);

  ListHitProbe tail;
  tail.hit_index = -1;
  tail.inside_bounds = true;
  tail.below_last_row = true;
  CHECK_EQ(fluxphrase::app::ResolveListInsertIndex(tail, 400, 3), 3);

  // 坏样本：界外且未命中行 → 无落点（界外一律取消由 DecideDrag 兜住）。
  ListHitProbe outside;
  outside.hit_index = -1;
  outside.inside_bounds = false;
  outside.below_last_row = true;
  CHECK_EQ(fluxphrase::app::ResolveListInsertIndex(outside, 30, 3), -1);
}

TEST_CASE(dragsort_decide_drag_covers_every_branch) {
  // 好样本：真正的位移。
  CHECK_EQ(static_cast<int>(DecideDrag(0, 2, 3, true, true).action),
           static_cast<int>(DragAction::kMove));
  CHECK_EQ(DecideDrag(0, 2, 3, true, true).insert_index, 2);
  // 跨 scope 优先级最高：即便落点合法也只提示（D-7）。
  CHECK_EQ(static_cast<int>(DecideDrag(0, 2, 3, true, false).action),
           static_cast<int>(DragAction::kCrossScope));
  // 落回原位：插到自身之前或之后。
  CHECK_EQ(static_cast<int>(DecideDrag(1, 1, 3, true, true).action),
           static_cast<int>(DragAction::kNoChange));
  CHECK_EQ(static_cast<int>(DecideDrag(1, 2, 3, true, true).action),
           static_cast<int>(DragAction::kNoChange));
  // 坏样本：界外 / 无落点 / 越界 / 空 scope / from 越界 → 取消且不写盘。
  CHECK_EQ(static_cast<int>(DecideDrag(1, 2, 3, false, true).action),
           static_cast<int>(DragAction::kCancel));
  CHECK_EQ(static_cast<int>(DecideDrag(1, -1, 3, true, true).action),
           static_cast<int>(DragAction::kCancel));
  CHECK_EQ(static_cast<int>(DecideDrag(1, 4, 3, true, true).action),
           static_cast<int>(DragAction::kCancel));
  CHECK_EQ(static_cast<int>(DecideDrag(1, 1, 0, true, true).action),
           static_cast<int>(DragAction::kCancel));
  CHECK_EQ(static_cast<int>(DecideDrag(3, 1, 3, true, true).action),
           static_cast<int>(DragAction::kCancel));
  // 跨 scope 时界外仍优先提示（不静默吞掉用户的越界拖放）。
  CHECK_EQ(static_cast<int>(DecideDrag(0, 2, 3, false, false).action),
           static_cast<int>(DragAction::kCrossScope));
  // D-F4 配对：同一非法落点 insert=-1，同 scope ⇒ 取消（上面 :130 已锁）；跨 scope ⇒ 仍优先提示。
  // 这条防止「跨父级被取消分支吞掉」与「未命中时残留跨父级状态」两类退化（m-3 的纯函数侧）。
  CHECK_EQ(static_cast<int>(DecideDrag(1, -1, 3, true, false).action),
           static_cast<int>(DragAction::kCrossScope));
}

TEST_CASE(dragsort_apply_drag_order_uses_pre_removal_slot) {
  const Ids ids{5, 6, 7};
  // 好样本：向下移到「第 3 行之前」（移除后落到末尾）。
  CHECK(Eq(fluxphrase::app::ApplyDragOrder(ids, 0, 3), Ids{6, 7, 5}));
  // 好样本：向上移到开头。
  CHECK(Eq(fluxphrase::app::ApplyDragOrder(ids, 2, 0), Ids{7, 5, 6}));
  // 好样本：中间落位。
  CHECK(Eq(fluxphrase::app::ApplyDragOrder(ids, 0, 2), Ids{6, 5, 7}));
  // 坏样本：入参非法 → 原样返回副本，长度不变，绝不产出残缺序列。
  CHECK(Eq(fluxphrase::app::ApplyDragOrder(ids, -1, 1), ids));
  CHECK(Eq(fluxphrase::app::ApplyDragOrder(ids, 1, 9), ids));
  CHECK(Eq(fluxphrase::app::ApplyDragOrder(Ids{}, 0, 0), Ids{}));
  const Ids moved = fluxphrase::app::ApplyDragOrder(ids, 0, 3);
  CHECK_EQ(moved.size(), ids.size());
}

TEST_CASE(dragsort_list_drag_anchor_prefers_notify_item_over_hit) {
  using fluxphrase::app::ListDragAnchor;
  // D-F2：LVN_BEGINDRAG 的 iItem 是被拖行的权威来源，坐标命中只作兜底。
  // 好样本：通知给了行号、坐标不可信（命中失败）→ 仍取 iItem。
  CHECK_EQ(ListDragAnchor(2, -1), 2);
  // 好样本：通知没给行号（异常/兼容路径）→ 回退到坐标命中。
  CHECK_EQ(ListDragAnchor(-1, 1), 1);
  // 坏样本：两者都无效 → 无锚点，调用方必须早退，不得拿 -1 去取行。
  CHECK_EQ(ListDragAnchor(-1, -1), -1);
  // 坏样本：iItem=0 是合法首行，不得被当成「无效」而回退到坐标（真值判断必须是 >=0）。
  CHECK_EQ(ListDragAnchor(0, 3), 0);
}

// ---- 混合视图（全部短语）的分桶落点与拒绝反馈 ----

TEST_CASE(dragsort_drop_target_maps_mixed_row_to_scope_index) {
  using fluxphrase::app::ListDropTarget;
  using fluxphrase::app::ResolveListDropTarget;
  // 全部短语视图的行序 = [1(甲类), 2(乙类), 3(甲类), 4(甲类)]，甲类桶 = {1,3,4}，
  // 桶成员可见行下标 = {0,2,3}（行下标与 scope 下标不再相等）。
  const Ids scope{1, 3, 4};
  const std::vector<int> bucket_rows{0, 2, 3};
  ListHitProbe probe;
  probe.hit_index = 2;  // 命中第 3 行 = 短语 3，同桶
  probe.row_top = 40;
  probe.row_bottom = 60;
  probe.inside_bounds = true;

  // 好样本：命中同桶行的上半 ⇒ 插入位是 scope 下标 1（不是行下标 2），线锚在该可见行之上。
  const ListDropTarget before = ResolveListDropTarget(probe, 3, 45, scope, bucket_rows);
  CHECK_EQ(before.insert_index, 1);
  CHECK_EQ(before.mark_row, 2);
  CHECK(before.mark_after == false);
  // 好样本：同一行下半 ⇒ scope 下标 +1 = 2，线画在该行之下。
  const ListDropTarget after = ResolveListDropTarget(probe, 3, 58, scope, bucket_rows);
  CHECK_EQ(after.insert_index, 2);
  CHECK_EQ(after.mark_row, 2);
  CHECK(after.mark_after == true);
  // 好样本：桶首行的中线边界（y<=mid 判行前 / y>mid 判行后）⇒ 插入位 0 与 1；
  // 这两个落点由 DecideDrag 判 kNoChange，不会白写一次盘。
  ListHitProbe first_row;
  first_row.hit_index = 0;
  first_row.row_top = 0;
  first_row.row_bottom = 20;
  first_row.inside_bounds = true;
  CHECK_EQ(ResolveListDropTarget(first_row, 1, 10, scope, bucket_rows).insert_index, 0);
  CHECK_EQ(ResolveListDropTarget(first_row, 1, 11, scope, bucket_rows).insert_index, 1);

  // 好样本（修复前是死区）：命中异桶行（第 1 行是乙类的短语 2）仍给出确定性桶内落点 ——
  // 上方同桶行数 = 1（行 0），插入位 1；线锚在下一同桶行 2 之上，绝不把行下标当插入位。
  ListHitProbe foreign;
  foreign.hit_index = 1;
  foreign.row_top = 20;
  foreign.row_bottom = 40;
  foreign.inside_bounds = true;
  const ListDropTarget over_foreign = ResolveListDropTarget(foreign, 2, 35, scope, bucket_rows);
  CHECK_EQ(over_foreign.insert_index, 1);
  CHECK_EQ(over_foreign.mark_row, 2);
  CHECK(over_foreign.mark_after == false);
  // 异类行上半与下半同槽：异类行不是桶成员，跨过它的半行不改变桶内次序。
  CHECK_EQ(ResolveListDropTarget(foreign, 2, 21, scope, bucket_rows).insert_index, 1);
  // 异类行位于最后一个同桶行之下 ⇒ 插入位 = total，线锚在最后同桶行之下。
  ListHitProbe foreign_tail;
  foreign_tail.hit_index = 5;
  foreign_tail.row_top = 200;
  foreign_tail.row_bottom = 240;
  foreign_tail.inside_bounds = true;
  const ListDropTarget tail_over_foreign =
      ResolveListDropTarget(foreign_tail, 9, 230, scope, bucket_rows);
  CHECK_EQ(tail_over_foreign.insert_index, 3);
  CHECK_EQ(tail_over_foreign.mark_row, 3);
  CHECK(tail_over_foreign.mark_after == true);
  // 坏样本：命中行 id 不在 scope（数据与 scope 脱节）⇒ 不得按 scope 下标硬解释，
  // 只能按可见行位置换算（行 2 上方仅 1 个同桶行 ⇒ 插入位 1）。
  CHECK_EQ(ResolveListDropTarget(probe, 0, 45, scope, bucket_rows).insert_index, 1);
  // 坏样本：bucket_rows 长度与 scope 不一致 / 为空 ⇒ 无落点，不凭残缺映射造出落点。
  CHECK_EQ(ResolveListDropTarget(probe, 3, 45, scope, std::vector<int>{0, 2}).insert_index, -1);
  CHECK_EQ(ResolveListDropTarget(probe, 3, 45, scope, std::vector<int>{}).insert_index, -1);
}

TEST_CASE(dragsort_drop_target_tail_snap_anchors_to_bucket_last_row) {
  using fluxphrase::app::ListDropTarget;
  using fluxphrase::app::ResolveListDropTarget;
  // 单分类视图：桶成员行下标连续 {0,1,2}，行为与既有尾部吸附一致。
  const Ids scope{5, 6, 7};
  const std::vector<int> sequential{0, 1, 2};
  ListHitProbe gap;
  gap.hit_index = -1;  // 光标落在列表内、最后一行之下的空白
  gap.inside_bounds = true;
  gap.below_last_row = true;

  // 好样本：单分类视图尾部吸附 —— 落点 total，线画在最后一行（下标 2）之下。
  const ListDropTarget snapped = ResolveListDropTarget(gap, 0, 500, scope, sequential);
  CHECK_EQ(snapped.insert_index, 3);
  CHECK_EQ(snapped.mark_row, 2);
  CHECK(snapped.mark_after == true);
  // 好样本（修复前是死区）：混合视图尾部同样吸附到本桶末尾，线锚在最后一个同桶行
  // （可见行 4）之下，而不是列表最后一行之下。
  const Ids mixed_scope{10, 11};
  const ListDropTarget mixed_snap =
      ResolveListDropTarget(gap, 0, 500, mixed_scope, std::vector<int>{1, 4});
  CHECK_EQ(mixed_snap.insert_index, 2);
  CHECK_EQ(mixed_snap.mark_row, 4);
  CHECK(mixed_snap.mark_after == true);
  // 坏样本：界外（拖出列表）⇒ 无落点，即便 below_last_row 残留为真也不吸附。
  ListHitProbe outside;
  outside.hit_index = -1;
  outside.inside_bounds = false;
  outside.below_last_row = true;
  const ListDropTarget dropped = ResolveListDropTarget(outside, 0, 500, scope, sequential);
  CHECK_EQ(dropped.insert_index, -1);
  CHECK_EQ(dropped.mark_row, -1);
  // 坏样本：界内但不在最后一行下方（表头上方空白）⇒ 无落点，不得误吸附。
  ListHitProbe above;
  above.hit_index = -1;
  above.inside_bounds = true;
  above.below_last_row = false;
  CHECK_EQ(ResolveListDropTarget(above, 0, 2, scope, sequential).insert_index, -1);
  // 坏样本：空 scope ⇒ 吸附不得凭空造出落点。
  CHECK_EQ(ResolveListDropTarget(gap, 0, 500, Ids{}, std::vector<int>{}).insert_index, -1);
}

TEST_CASE(dragsort_single_category_view_flag_only_all_is_mixed) {
  using fluxphrase::app::IsSingleCategoryView;
  // 好样本：真实分类与默认分类的列表内只有一个分桶 ⇒ 可以吸附。
  CHECK(IsSingleCategoryView(7) == true);
  CHECK(IsSingleCategoryView(0) == true);
  // 坏样本：-1 = 全部短语（跨分类混合），以及任何异常负值 ⇒ 不可吸附。
  CHECK(IsSingleCategoryView(-1) == false);
  CHECK(IsSingleCategoryView(-9) == false);
}

TEST_CASE(dragsort_every_reject_reason_has_visible_hint) {
  using fluxphrase::app::DragReject;
  using fluxphrase::app::DragRejectHint;
  // fixup2 F2：拒绝起拖必须能在状态栏看到，且各原因文案互不相同，
  // 否则用户无法区分「搜索挡的」「节点不对」还是「行没定位到」。
  CHECK(DragRejectHint(DragReject::kNone) == nullptr);
  // fixup3 F1（m-1）：树起拖定位不到节点也是拒绝原因，一并纳入断言 ⇒ 共 5 个原因。
  // 新增 case 漏写文案 / 返回 nullptr / 与别的文案撞车，这里都会变红。
  const DragReject reasons[] = {DragReject::kSearchActive, DragReject::kEmptyList,
                                DragReject::kRowUnresolved, DragReject::kNotCategory,
                                DragReject::kTreeNodeUnresolved};
  const size_t count = sizeof(reasons) / sizeof(reasons[0]);
  auto Text = [](DragReject reason) -> std::wstring {
    const wchar_t* hint = DragRejectHint(reason);
    return hint != nullptr ? std::wstring(hint) : std::wstring();
  };
  for (size_t i = 0; i < count; ++i) {
    CHECK(DragRejectHint(reasons[i]) != nullptr);
    CHECK(!Text(reasons[i]).empty());
  }
  for (size_t i = 0; i < count; ++i) {
    for (size_t j = i + 1; j < count; ++j) CHECK(Text(reasons[i]) != Text(reasons[j]));
  }
  // 坏样本：未登记的枚举值不得静默给出空提示。
  CHECK(DragRejectHint(static_cast<DragReject>(999)) == nullptr);
}

TEST_CASE(dragsort_mixed_bucket_order_matches_category_display_order) {
  using fluxphrase::app::FilterBucketIds;
  // F1 的前提：混合视图行序 = 全局 (sort,id) 序；桶成员必须由产品函数 FilterBucketIds 产出。
  // fixup3 F2 改掉原先的自建硬编码分桶（`if (id == 10 || id == 11 || id == 12)` 断言测试自己，
  // 任何产品变异都打不红）。ManagerWindow::ScopePhraseIds 正是按下面的形状调它：
  // (id, category_id) 对按显示序喂进去，取回该分类桶的显示序。
  const Ids row_order = Keys({{10, 2}, {20, 1}, {11, 2}, {30, 0}, {12, 5}});
  // 行序锚点：下面的归属表按界面自上而下的顺序写，显示序语义若变这里先红。
  CHECK(Eq(row_order, Ids{30, 20, 10, 11, 12}));
  // (短语 id, 所属分类 id) —— 归属是输入数据，不是判定逻辑。
  const std::vector<std::pair<int64_t, int64_t>> id_owner = {
      {30, 9}, {20, 8}, {10, 7}, {11, 7}, {12, 7}};

  // 好样本：桶成员与桶内顺序 = 该桶自身的显示序（同类行在界面上的自上而下顺序）。
  const Ids bucket = FilterBucketIds(id_owner, 7);
  CHECK(Eq(bucket, Keys({{10, 2}, {11, 2}, {12, 5}})));
  CHECK(Eq(bucket, Ids{10, 11, 12}));
  CHECK_EQ(bucket.size(), static_cast<size_t>(3));  // 全量成员，不得漏（D-4：非 visible()）
  // 坏样本：桶成员不全（例如误取 visible() 而非全量 scope）⇒ 立刻暴露。
  CHECK(!Eq(bucket, Ids{10, 12}));
  // 坏样本：别的桶不得混进来，每桶只拿自己的成员。
  CHECK(Eq(FilterBucketIds(id_owner, 8), Ids{20}));
  CHECK(Eq(FilterBucketIds(id_owner, 9), Ids{30}));
  // 坏样本：空桶与空输入都得空序列，不崩不脏。
  CHECK(Eq(FilterBucketIds(id_owner, 999), Ids{}));
  CHECK(Eq(FilterBucketIds(std::vector<std::pair<int64_t, int64_t>>{}, 7), Ids{}));
  // 坏样本：只保持输入序、不得自己按 id 重排 —— 界面行序倒过来，桶内顺序必须跟着倒。
  const std::vector<std::pair<int64_t, int64_t>> bottom_up = {
      {12, 7}, {11, 7}, {10, 7}};
  CHECK(Eq(FilterBucketIds(bottom_up, 7), Ids{12, 11, 10}));
  // 桶内下标：ResolveListDropTarget 靠它把界面行换算成 scope 插入位。
  CHECK_EQ(fluxphrase::app::IndexOfId(bucket, 20), -1);
  CHECK_EQ(fluxphrase::app::IndexOfId(bucket, 11), 1);
}
