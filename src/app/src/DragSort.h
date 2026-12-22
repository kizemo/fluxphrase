#pragma once

// 拖拽排序（Task 6）。分两层，边界与 DialogLogic.h 同一纪律：
//   纯函数（落点/中线/同 scope 判定/新序构造）—— 不含窗口调用，可在无窗口环境单测；
//   Win32 薄壳（命中测试 / 取行矩形 / 画插入线）—— 只发 SendMessage，不做任何排序决策。
// 必须留在 app 层：fluxmanager 禁止链接 user32/comctl32/shell32（计划 §6 约束 12）。

#include <windows.h>
#include <commctrl.h>

#include <cstdint>
#include <utility>
#include <vector>

namespace fluxphrase::app {

// ---- 纯函数 ----

// 显示序的最小输入：id + 排序键。
struct SortKey {
  int64_t id = 0;
  int sort = 0;
};

// 显示序 = sort 升序、同 sort 按 id 升序（与 phrase-core SearchPhrases 的排序一致）。
// 界面看到的顺序与传给 Session::Reorder* 的顺序因此同源。
std::vector<int64_t> OrderIdsByDisplay(std::vector<SortKey> keys);

// ids 中 id 的下标；不存在返回 -1。也用作「命中项是否落在同一 scope」的判定。
int IndexOfId(const std::vector<int64_t>& ids, int64_t id);

// 分桶成员提取（Task 6 fixup3 F2）：从 (id, owner) 对里取 owner 等值的那些 id，保持输入序。
// 输入序即界面行序（全局显示序），故过滤结果就是「同一个 owner 下的行」自上而下的顺序 ——
// 这正是混合视图分桶重排成立的前提：桶内提交序必须与界面上看到的同类行序一致。
// 产品接线：ManagerWindow::ScopePhraseIds / ScopeCategoryIds（不是只给测试用的影子实现）。
std::vector<int64_t> FilterBucketIds(const std::vector<std::pair<int64_t, int64_t>>& id_owner,
                                     int64_t owner);

// 命中行的上下边界与光标 y 比较 → 插入位（「移除前」口径，取值 0..total）：
// 光标在行中线及以上 → 插到该行之前（hit_index）；中线以下 → 之后（hit_index + 1）。
// hit_index < 0（未命中行）返回 -1。
int RowInsertIndex(int hit_index, long cursor_y, long row_top, long row_bottom);

// 未命中行时的尾部吸附：光标落在列表内、最后一行下边界之下 → 追加到末尾（total）；
// 其余（表头上方、空列表、界外）→ -1（取消）。
int ClampInsertIndex(bool inside_bounds, bool below_last_row, int total);

// 列表起拖时被拖行的仲裁（D-F1/D-F2）：LVN_BEGINDRAG 的 lParam 是 NMLISTVIEW，
// 官方文档保证只有 iItem 有效（其余成员为 0），故 iItem 是权威来源；hit_index（LVM_HITTEST）
// 只在 iItem 无效时兜底。返回 >= 0 = 锚定行下标；-1 = 两来源都无效，拒绝进入拖拽。
int ListDragAnchor(int i_item, int hit_index);

// 列表当前是不是「只有一个分桶」的视图：树选中 -1 全部短语 → false；
// 0 默认分类与 >0 真实分类 → true（此时列表内不会夹别的分类）。
// Task 6 fixup2 F1：全部短语视图不再用它拒绝起拖（改为按分类分桶重排），
// 只用它决定尾部吸附是否可用 —— 混合视图里列表末尾可能是别的分类，
// 吸附会把插入线画到异类行之下。
bool IsSingleCategoryView(int64_t current_category_id);

// 拒绝起拖的原因（fixup2 F2）。每个非 kNone 的原因都必须能在状态栏看到，
// 否则用户只会得到「拖了没反应」这种无法自查的结果。
enum class DragReject {
  kNone,               // 未拒绝
  kSearchActive,       // 搜索结果显示中（D-5）
  kEmptyList,          // 列表里没有行
  kRowUnresolved,      // 起拖行定位不了：行下标无效 / 行 id 缺失 / 短语不在分桶内
  kNotCategory,        // 树节点是根「全部短语」或「默认分类」，不是可重排的真实分类
  kTreeNodeUnresolved, // 树起拖定位不了节点：通知里没有 hItem，回退取选中项也取不到（fixup3 F1）
};

// 拒绝起拖的可见提示；kNone → nullptr。文案集中在此，便于单测断言「有反馈」。
const wchar_t* DragRejectHint(DragReject reason);

enum class DragAction {
  kCancel,     // 不提交也不提示（界外 / 无落点）
  kNoChange,   // 落回原位：不写盘、不改选中
  kMove,       // 提交重排
  kCrossScope, // 跨父级 / 跨分类：只提示不执行（D-7）
};

struct DragDecision {
  DragAction action = DragAction::kCancel;
  int insert_index = -1;
};

// 一次拖放的裁决。
//   same_scope == false            → kCrossScope
//   inside_bounds == false         → kCancel（拖出列表 = 取消、不写盘）
//   total/from/insert 越界或 insert < 0 → kCancel
//   insert == from 或 == from + 1   → kNoChange（落回原位）
//   其余                            → kMove
DragDecision DecideDrag(int from_index, int insert_index, int total, bool inside_bounds,
                        bool same_scope);

// 把 ids[from_index] 搬到 insert_index 指示的行位（「移除前」口径）后返回新序列。
// 长度必须与输入相同；入参非法时原样返回副本（不产生残缺序列）。
std::vector<int64_t> ApplyDragOrder(const std::vector<int64_t>& ids, int from_index,
                                    int insert_index);

// ---- Win32 薄壳 ----

// 列表命中探针：hit_index = LVM_HITTEST 命中的行（-1 未命中）；
// row_top/row_bottom = 该行 LVM_GETITEMRECT 的上下边界（list 客户区坐标）；
// inside_bounds = 光标是否仍在 list 客户区内；
// below_last_row = 未命中行且光标在最后一行下边界之下。
struct ListHitProbe {
  int hit_index = -1;
  long row_top = 0;
  long row_bottom = 0;
  bool inside_bounds = false;
  bool below_last_row = false;
};

// 先算插入位再决定是否画线：命中行 → 按 cursor_y 与该行中线比较；
// 未命中行 → 尾部吸附（ClampInsertIndex）；两者都不成立 → -1（取消）。
int ResolveListInsertIndex(const ListHitProbe& probe, long cursor_y, int total);

// 列表拖拽的落点：scope 坐标的插入位 + 插入线锚定的可见行。
struct ListDropTarget {
  int insert_index = -1;  // scope 坐标插入位（「移除前」口径）；-1 = 无落点（取消）
  int mark_row = -1;      // 插入线锚定的可见行下标；-1 = 不画线
  bool mark_after = false;
};

// 单分类视图与混合（全部短语）视图统一的落点仲裁（同分类桶内重排）：
//   scope       = 被拖项所属桶的全量成员，按显示序（桶内下标即 scope 下标）；
//   bucket_rows = 这些成员当前在列表里自上而下的可见行下标（升序，长度必须等于 scope.size()）。
//   命中同桶行  → 按该行中线取桶内插入位，线锚在该行；
//   命中异类行  → 按可见行位置换算：桶内插入位 = 位于该行上方的同桶行数，
//                 线锚在下一同桶行之上（无下一行则锚在最后同桶行之下）；异类行不再是死区；
//   未命中行 + 界内 + 最后一行下方 → 尾部吸附：插入位 = total，锚在最后同桶行之下（混合视图同样可用）；
//   界外 / 表头上方 / 空桶 / bucket_rows 与 scope 长度不一致 → 无落点（取消）。
// 单分类视图里 bucket_rows == {0..total-1}，行为与 ResolveListInsertIndex 一致。
ListDropTarget ResolveListDropTarget(const ListHitProbe& probe, int64_t hit_id, long cursor_y,
                                     const std::vector<int64_t>& scope,
                                     const std::vector<int>& bucket_rows);

ListHitProbe ProbeListHit(HWND list, POINT pt);

// 插入线：ListView_SetInsertMark（comctl32 v6，app 侧已带 manifest）。
// index < 0 清除；after = true 表示线画在 index 行之下（拖到末尾时用 total-1 + after）。
void ShowListInsertMark(HWND list, int index, bool after);

// 树命中节点（TVM_HITTEST，pt 为 tree 客户区坐标）；未命中返回 nullptr。
HTREEITEM HitTestTreeItem(HWND tree, POINT pt);

// 整行矩形（TreeView_GetItemRect fTRUE）。成功 true。
bool GetTreeItemRect(HWND tree, HTREEITEM item, RECT* out);

// 节点 lParam 中存的分类 id；失败 0。
int64_t GetTreeItemId(HWND tree, HTREEITEM item);

// 第 index 行 lParam 中存的短语 id；失败 0。
int64_t GetListItemId(HWND list, int index);

}  // namespace fluxphrase::app
