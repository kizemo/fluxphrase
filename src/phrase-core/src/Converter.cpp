#include "phrasecore/Converter.h"
#include <algorithm>

namespace phrasecore {

ImportReport ImportFluxing(Library& lib, const std::vector<FluxingPhrase>& src) {
  ImportReport report;
  for (const auto& s : src) {
    if (s.text.empty()) {
      ++report.skipped_empty;
      continue;
    }
    int64_t cat_id = 0;
    if (!s.category.empty()) {
      Category* c = lib.FindCategoryByName(s.category);
      if (!c) {
        c = &lib.AddCategory(s.category, 0);
        ++report.categories_created;
      }
      cat_id = c->id;
    }
    bool dup = false;
    for (const auto& p : lib.phrases) {
      if (p.category_id == cat_id && p.content == s.text) {
        dup = true;
        break;
      }
    }
    if (dup) {
      ++report.skipped_duplicate;
      continue;
    }
    lib.AddPhrase(s.text, cat_id);
    ++report.imported;
  }
  return report;
}

std::vector<FluxingPhrase> ExportFluxing(const Library& lib) {
  std::vector<const Category*> cats;
  for (const auto& c : lib.categories) cats.push_back(&c);
  std::sort(cats.begin(), cats.end(), [](const Category* a, const Category* b) {
    if (a->sort != b->sort) return a->sort < b->sort;
    return a->id < b->id;
  });
  std::vector<FluxingPhrase> out;
  auto emit = [&](int64_t cat_id, const std::wstring& name) {
    std::vector<const Phrase*> ps;
    for (const auto& p : lib.phrases)
      if (p.category_id == cat_id && !p.content.empty()) ps.push_back(&p);
    std::sort(ps.begin(), ps.end(), [](const Phrase* a, const Phrase* b) {
      if (a->sort != b->sort) return a->sort < b->sort;
      return a->id < b->id;
    });
    for (const auto* p : ps) out.push_back({p->content, name});
  };
  emit(0, L"");  // 默认分类先，写空
  for (const auto* c : cats) emit(c->id, c->name);  // 叶子名
  return out;
}

}  // namespace phrasecore
