#include "fluxconfig/I18n.h"
#include "DragSort.h"

#include <commctrl.h>

#include <algorithm>
#include <cstdint>
#include <vector>

namespace fluxphrase::app {

// ---- 纯函数 ----

std::vector<int64_t> OrderIdsByDisplay(std::vector<SortKey> keys) {
  std::sort(keys.begin(), keys.end(),
            [](const SortKey& a, const SortKey& b) {
              if (a.sort != b.sort) return a.sort < b.sort;
              return a.id < b.id;
            });
  std::vector<int64_t> ids;
  ids.reserve(keys.size());
  for (const SortKey& k : keys) ids.push_back(k.id);
  return ids;
}

int IndexOfId(const std::vector<int64_t>& ids, int64_t id) {
  for (int i = 0; i < static_cast<int>(ids.size()); ++i) {
    if (ids[static_cast<size_t>(i)] == id) return i;
  }
  return -1;
}

std::vector<int64_t> FilterBucketIds(const std::vector<std::pair<int64_t, int64_t>>& id_owner,
                                     int64_t owner) {
  std::vector<int64_t> ids;
  ids.reserve(id_owner.size());
  for (const std::pair<int64_t, int64_t>& entry : id_owner) {
    if (entry.second != owner) continue;
    ids.push_back(entry.first);
  }
  return ids;
}

int RowInsertIndex(int hit_index, long cursor_y, long row_top, long row_bottom) {
  if (hit_index < 0) return -1;
  // 行中线：整数除法即可，边界以「及以上算行前」为准（cursor_y <= mid → 行前）。
  const long mid = row_top + (row_bottom - row_top) / 2;
  return cursor_y <= mid ? hit_index : hit_index + 1;
}

int ClampInsertIndex(bool inside_bounds, bool below_last_row, int total) {
  if (total <= 0) return -1;
  if (inside_bounds && below_last_row) return total;
  return -1;
}

int ListDragAnchor(int i_item, int hit_index) {
  if (i_item >= 0) return i_item;
  if (hit_index >= 0) return hit_index;
  return -1;
}

bool IsSingleCategoryView(int64_t current_category_id) { return current_category_id >= 0; }

const wchar_t* DragRejectHint(DragReject reason) {
  switch (reason) {
    case DragReject::kNone:
      return nullptr;
    case DragReject::kSearchActive:
      return Tr(L"搜索结果显示中不能拖拽排序，请先清空搜索框再拖");
    case DragReject::kEmptyList:
      return Tr(L"当前列表没有可拖拽的短语");
    case DragReject::kRowUnresolved:
      return Tr(L"没能确定要拖拽的行，请在列表行上按住左键拖动");
    case DragReject::kNotCategory:
      return Tr(L"『全部短语』与『默认分类』不能整体重排，请拖住具体分类节点");
    case DragReject::kTreeNodeUnresolved:
      return Tr(L"没能确定要拖拽的分类节点，请在具体分类节点上按住左键拖动");
  }
  return nullptr;
}

DragDecision DecideDrag(int from_index, int insert_index, int total, bool inside_bounds,
                        bool same_scope) {
  DragDecision decision;
  if (!same_scope) {
    decision.action = DragAction::kCrossScope;
    return decision;
  }
  if (!inside_bounds) return decision;
  if (total <= 0) return decision;
  if (from_index < 0 || from_index >= total) return decision;
  if (insert_index < 0 || insert_index > total) return decision;
  decision.insert_index = insert_index;
  if (insert_index == from_index || insert_index == from_index + 1) {
    decision.action = DragAction::kNoChange;
  } else {
    decision.action = DragAction::kMove;
  }
  return decision;
}

std::vector<int64_t> ApplyDragOrder(const std::vector<int64_t>& ids, int from_index,
                                    int insert_index) {
  const int total = static_cast<int>(ids.size());
  if (total == 0) return ids;
  if (from_index < 0 || from_index >= total) return ids;
  if (insert_index < 0 || insert_index > total) return ids;

  std::vector<int64_t> out;
  out.reserve(static_cast<size_t>(total));
  const int64_t moved = ids[static_cast<size_t>(from_index)];
  // insert_index 是「移除前」口径：移除自身后，原本在其后的元素整体左移一位。
  int target = insert_index > from_index ? insert_index - 1 : insert_index;
  if (target > total - 1) target = total - 1;
  if (target < 0) target = 0;
  for (int i = 0; i < total; ++i) {
    if (i == from_index) continue;
    out.push_back(ids[static_cast<size_t>(i)]);
  }
  out.insert(out.begin() + target, moved);
  return out;
}

// ---- Win32 薄壳 ----

ListHitProbe ProbeListHit(HWND list, POINT pt) {
  ListHitProbe probe;
  if (list == nullptr) return probe;

  RECT bounds{};
  if (GetClientRect(list, &bounds)) probe.inside_bounds = PtInRect(&bounds, pt) != FALSE;

  LVHITTESTINFO hit{};
  hit.pt = pt;
  const int index = ListView_HitTest(list, &hit);  // LVM_HITTEST
  probe.hit_index = index;
  if (index >= 0) {
    RECT rc{};
    if (SendMessageW(list, LVM_GETITEMRECT, static_cast<WPARAM>(index),
                     reinterpret_cast<LPARAM>(&rc))) {
      probe.row_top = rc.top;
      probe.row_bottom = rc.bottom;
    }
    return probe;
  }

  const int count = ListView_GetItemCount(list);
  if (count > 0) {
    RECT last{};
    if (SendMessageW(list, LVM_GETITEMRECT, static_cast<WPARAM>(count - 1),
                     reinterpret_cast<LPARAM>(&last))) {
      probe.below_last_row = pt.y > last.bottom;
    }
  }
  return probe;
}

int ResolveListInsertIndex(const ListHitProbe& probe, long cursor_y, int total) {
  if (probe.hit_index >= 0) {
    return RowInsertIndex(probe.hit_index, cursor_y, probe.row_top, probe.row_bottom);
  }
  return ClampInsertIndex(probe.inside_bounds, probe.below_last_row, total);
}

ListDropTarget ResolveListDropTarget(const ListHitProbe& probe, int64_t hit_id, long cursor_y,
                                     const std::vector<int64_t>& scope,
                                     const std::vector<int>& bucket_rows) {
  const int total = static_cast<int>(scope.size());
  if (total <= 0 || bucket_rows.size() != static_cast<size_t>(total)) return ListDropTarget();

  // 插入位 insert 对应的插入线：insert 之后还有同桶行就锚在它之上，
  // 否则（insert == total）锚在最后一个同桶行之下。
  auto anchor = [&](int insert) {
    ListDropTarget target;
    target.insert_index = insert;
    if (insert < total) {
      target.mark_row = bucket_rows[static_cast<size_t>(insert)];
      target.mark_after = false;
    } else {
      target.mark_row = bucket_rows[static_cast<size_t>(total - 1)];
      target.mark_after = true;
    }
    return target;
  };

  if (probe.hit_index >= 0) {
    const int scope_index = IndexOfId(scope, hit_id);
    if (scope_index >= 0) {
      // 命中同桶行：scope 下标与可见行下标不同源，插入位必须用 scope 下标。
      const int insert = RowInsertIndex(scope_index, cursor_y, probe.row_top, probe.row_bottom);
      if (insert < 0) return ListDropTarget();
      ListDropTarget target;
      target.insert_index = insert;
      target.mark_row = probe.hit_index;
      target.mark_after = insert > scope_index;  // 中线以下 = 画在该行之下
      return target;
    }
    // 命中异类行：异类行不参与本桶次序，按它上方的同桶行数取插入槽；
    // 上半/下半同槽（跨过半行异类行并未跨过任何同桶行）。
    int insert = 0;
    while (insert < total && bucket_rows[static_cast<size_t>(insert)] < probe.hit_index) ++insert;
    return anchor(insert);
  }

  if (!probe.inside_bounds || !probe.below_last_row) return ListDropTarget();
  return anchor(total);  // 尾部吸附：锚在最后同桶行之下（不是列表最后一行）
}

void ShowListInsertMark(HWND list, int index, bool after) {
  if (list == nullptr) return;
  LVINSERTMARK mark{};
  mark.cbSize = static_cast<UINT>(sizeof(mark));
  mark.iItem = index;  // < 0 即清除插入线
  mark.dwFlags = after ? LVIM_AFTER : 0;
  ListView_SetInsertMark(list, &mark);
}

HTREEITEM HitTestTreeItem(HWND tree, POINT pt) {
  if (tree == nullptr) return nullptr;
  TVHITTESTINFO hit{};
  hit.pt = pt;
  return TreeView_HitTest(tree, &hit);  // TVM_HITTEST
}

bool GetTreeItemRect(HWND tree, HTREEITEM item, RECT* out) {
  if (tree == nullptr || item == nullptr || out == nullptr) return false;
  return TreeView_GetItemRect(tree, item, out, TRUE) != FALSE;  // TRUE = 整行
}

int64_t GetTreeItemId(HWND tree, HTREEITEM item) {
  if (tree == nullptr || item == nullptr) return 0;
  TVITEMW tv{};
  tv.mask = TVIF_PARAM;
  tv.hItem = item;
  if (!TreeView_GetItem(tree, &tv)) return 0;
  return static_cast<int64_t>(tv.lParam);
}

int64_t GetListItemId(HWND list, int index) {
  if (list == nullptr || index < 0) return 0;
  LVITEMW item{};
  item.mask = LVIF_PARAM;
  item.iItem = index;
  if (!ListView_GetItem(list, &item)) return 0;
  return static_cast<int64_t>(item.lParam);
}

}  // namespace fluxphrase::app
