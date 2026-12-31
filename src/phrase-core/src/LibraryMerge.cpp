#include "phrasecore/LibraryMerge.h"

#include <algorithm>
#include <map>
#include <vector>

namespace phrasecore {

namespace {

int CountSiblings(const Library& lib, int64_t parent_id) {
  int count = 0;
  for (const auto& c : lib.categories)
    if (c.parent_id == parent_id) ++count;
  return count;
}

int MaxSiblingSort(const Library& lib, int64_t parent_id) {
  int max_sort = 0;
  for (const auto& c : lib.categories)
    if (c.parent_id == parent_id && c.sort > max_sort) max_sort = c.sort;
  return max_sort;
}

const Category* FindSiblingByName(const Library& lib, int64_t parent_id,
                                  const std::wstring& name) {
  for (const auto& c : lib.categories)
    if (c.parent_id == parent_id && c.name == name) return &c;
  return nullptr;
}

bool CategoryHasPhrases(const Library& lib, int64_t category_id) {
  for (const auto& p : lib.phrases)
    if (p.category_id == category_id) return true;
  return false;
}

int MaxPhraseSort(const Library& lib, int64_t category_id) {
  int max_sort = 0;
  for (const auto& p : lib.phrases)
    if (p.category_id == category_id && p.sort > max_sort) max_sort = p.sort;
  return max_sort;
}

bool PhraseContentExists(const Library& lib, int64_t category_id,
                          const std::wstring& content) {
  for (const auto& p : lib.phrases)
    if (p.category_id == category_id && p.content == content) return true;
  return false;
}

// 分类深度（父链长度）：保证父分类先于子分类处理；父链成环时按上限截断。
int CategoryDepth(const Library& lib, int64_t id, int guard) {
  if (guard <= 0) return 0;
  const Category* c = lib.FindCategory(id);
  if (c == nullptr || c->parent_id == 0) return 1;
  return 1 + CategoryDepth(lib, c->parent_id, guard - 1);
}

}  // namespace

bool MergeLibrary(Library* target, const Library& incoming, LibraryMergeStats* stats) {
  if (target == nullptr) return false;
  LibraryMergeStats local;

  // 情形一：当前库为空 ⇒ 原样恢复（连 id 一起照搬，等价于整库替换）。
  if (target->categories.empty() && target->phrases.empty()) {
    target->categories = incoming.categories;
    target->phrases = incoming.phrases;
    target->next_id = incoming.next_id;
    int64_t max_id = 0;
    for (const auto& c : target->categories)
      if (c.id > max_id) max_id = c.id;
    for (const auto& p : target->phrases)
      if (p.id > max_id) max_id = p.id;
    if (target->next_id <= max_id) target->next_id = max_id + 1;
    local.categories_restored = (int)target->categories.size();
    local.phrases_restored = (int)target->phrases.size();
    if (stats != nullptr) *stats = local;
    return true;
  }

  // 情形二：合并。
  // 2.1 分类：父在前处理；同名同父级复用，其余新建（层级照搬）。
  std::vector<const Category*> order;
  order.reserve(incoming.categories.size());
  for (const auto& c : incoming.categories) order.push_back(&c);
  std::stable_sort(order.begin(), order.end(), [&incoming](const Category* a, const Category* b) {
    const int da = CategoryDepth(incoming, a->id, 32);
    const int db = CategoryDepth(incoming, b->id, 32);
    if (da != db) return da < db;
    if (a->sort != b->sort) return a->sort < b->sort;
    return a->id < b->id;
  });

  std::map<int64_t, int64_t> cat_map;  // 源分类 id → 目标分类 id
  for (const Category* c : order) {
    int64_t parent_target = 0;
    if (c->parent_id != 0) {
      const auto it = cat_map.find(c->parent_id);
      // 源文件里父分类不存在 ⇒ 该分类提升为顶级（内容不丢）。
      parent_target = (it != cat_map.end()) ? it->second : 0;
    }
    const Category* existing = FindSiblingByName(*target, parent_target, c->name);
    if (existing != nullptr) {
      cat_map[c->id] = existing->id;
      ++local.categories_reused;
      continue;
    }
    Category nc;
    nc.id = target->AllocId();
    nc.name = c->name;
    nc.parent_id = parent_target;
    // 该父级下还没有任何分类 ⇒ 沿用源排序号；否则追加到同级末尾。
    const int siblings = CountSiblings(*target, parent_target);
    nc.sort = (siblings == 0) ? c->sort : (MaxSiblingSort(*target, parent_target) + 1);
    target->categories.push_back(nc);
    cat_map[c->id] = nc.id;
    ++local.categories_added;
  }

  // 2.2 短语：同分类内容重复跳过，其余新增（编码 / 时间戳照搬，顺序与源一致）。
  std::map<int64_t, std::vector<const Phrase*>> groups;
  for (const auto& p : incoming.phrases) groups[p.category_id].push_back(&p);
  std::map<int64_t, bool> verbatim;  // 目标分类 id → 是否沿用源排序号
  for (auto& entry : groups) {
    std::vector<const Phrase*>& items = entry.second;
    std::stable_sort(items.begin(), items.end(), [](const Phrase* a, const Phrase* b) {
      if (a->sort != b->sort) return a->sort < b->sort;
      return a->id < b->id;
    });
    for (const Phrase* p : items) {
      int64_t target_cat = 0;
      if (p->category_id != 0) {
        const auto it = cat_map.find(p->category_id);
        if (it == cat_map.end()) {
          // 源文件里就没有这个分类 ⇒ 无处安放，跳过（不静默丢内容，计数可见）。
          ++local.phrases_skipped_no_category;
          continue;
        }
        target_cat = it->second;
      }
      if (PhraseContentExists(*target, target_cat, p->content)) {
        ++local.phrases_skipped_duplicate;
        continue;
      }
      auto vit = verbatim.find(target_cat);
      bool use_verbatim = false;
      if (vit == verbatim.end()) {
        // 目标分类原本为空 ⇒ 这一批沿用源排序号（源里的顺序被原样保留）。
        use_verbatim = !CategoryHasPhrases(*target, target_cat);
        verbatim[target_cat] = use_verbatim;
      } else {
        use_verbatim = vit->second;
      }
      Phrase np;
      np.id = target->AllocId();
      np.content = p->content;
      np.code = p->code;
      np.category_id = target_cat;
      np.sort = use_verbatim ? p->sort : (MaxPhraseSort(*target, target_cat) + 1);
      np.create_time = p->create_time;
      np.update_time = p->update_time;
      target->phrases.push_back(np);
      ++local.phrases_added;
    }
  }

  if (stats != nullptr) *stats = local;
  return true;
}

}  // namespace phrasecore
