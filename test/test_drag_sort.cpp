#include "harness.h"

#include <cstdint>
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
