#pragma once
#include "phrasecore/FluxingCodec.h"
#include "phrasecore/Model.h"
#include <vector>

namespace phrasecore {

struct ImportReport {
  int imported = 0;
  int skipped_duplicate = 0;
  int skipped_empty = 0;
  int categories_created = 0;
};

// Fluxing 平铺条目 → 富模型。分类名精确匹配/新建顶级；空分类→0；
// 去重键 content+category_id；code 置空；时间戳=导入时刻。
ImportReport ImportFluxing(Library& lib, const std::vector<FluxingPhrase>& src);

// 富模型 → Fluxing 平铺条目（有损：code/排序/时间戳/层级不携带）。
// 顺序：默认分类 0 先，分类按 (sort,id)，类内短语按 (sort,id)。
// 叶子名压平；空 content 跳过；孤儿分类短语不导出。
std::vector<FluxingPhrase> ExportFluxing(const Library& lib);

}  // namespace phrasecore
