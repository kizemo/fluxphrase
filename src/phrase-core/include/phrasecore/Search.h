#pragma once
#include "phrasecore/Model.h"
#include <vector>

namespace phrasecore {

// category_filter: -1=全部, 0=仅默认分类, 其他=仅该分类。
// 大小写不敏感子串匹配 content + 真实分类名（分类 0 不贡献名字）。
// 空 query = 范围内全量。结果排序：sort 升序，tie 时 id 升序。
std::vector<const Phrase*> SearchPhrases(const Library& lib,
                                         const std::wstring& query,
                                         int64_t category_filter = -1);

}  // namespace phrasecore
