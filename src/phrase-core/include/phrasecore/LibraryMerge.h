#pragma once

// 导入语义：把一份短语库并进当前库（Task 7）。
//
// 两种情形：
//   * 当前库完全为空（无分类无短语）⇒ 原样恢复：id / parent_id / sort / code / 时间戳全部照搬，
//     于是「导出 → 导入」在空库上是逐字还原（换机器迁移走这条路）。
//   * 当前库非空 ⇒ 合并：同名同父级的分类复用，其余新建（层级照搬）；同分类内内容重复的短语
//     跳过，其余新增（编码与时间戳照搬）。新增项保持源文件里的相对顺序；目标分类原本为空时
//     沿用源排序号，否则追加到该分类末尾。现有数据一律不删、不改。

#include "phrasecore/Model.h"

namespace phrasecore {

struct LibraryMergeStats {
  int categories_restored = 0;          // 原样恢复的分类数
  int categories_added = 0;             // 合并时新建的分类数
  int categories_reused = 0;            // 合并时复用的同名同父级分类数
  int phrases_restored = 0;             // 原样恢复的短语数
  int phrases_added = 0;                // 合并时新增的短语数
  int phrases_skipped_duplicate = 0;    // 同分类内容重复而跳过
  int phrases_skipped_no_category = 0;  // 源分类在源文件里就不存在而跳过
};

// 把 incoming 并进 target。target 为 nullptr ⇒ 返回 false。
bool MergeLibrary(Library* target, const Library& incoming, LibraryMergeStats* stats);

}  // namespace phrasecore
