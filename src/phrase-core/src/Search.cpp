#include "phrasecore/Search.h"
#include <algorithm>
#include <cwctype>

namespace phrasecore {

static std::wstring ToLower(const std::wstring& s) {
  std::wstring r = s;
  for (auto& ch : r) ch = (wchar_t)towlower(ch);
  return r;
}

std::vector<const Phrase*> SearchPhrases(const Library& lib,
                                         const std::wstring& query,
                                         int64_t category_filter) {
  std::wstring q = ToLower(query);
  std::vector<const Phrase*> hits;
  for (const auto& p : lib.phrases) {
    if (category_filter != -1 && p.category_id != category_filter) continue;
    if (!q.empty()) {
      bool matched = ToLower(p.content).find(q) != std::wstring::npos;
      if (!matched && p.category_id != 0) {
        const Category* c = lib.FindCategory(p.category_id);
        if (c && ToLower(c->name).find(q) != std::wstring::npos) matched = true;
      }
      if (!matched) continue;
    }
    hits.push_back(&p);
  }
  std::sort(hits.begin(), hits.end(), [](const Phrase* a, const Phrase* b) {
    if (a->sort != b->sort) return a->sort < b->sort;
    return a->id < b->id;
  });
  return hits;
}

}  // namespace phrasecore
