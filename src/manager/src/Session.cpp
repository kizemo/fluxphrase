#include "fluxconfig/I18n.h"
#include "fluxmanager/Session.h"

#include "fluxmanager/AtomicFile.h"
#include "phrasecore/Search.h"

namespace fluxmanager {

Session::Session(phrasecore::Library initial, std::wstring path)
    : library_(std::move(initial)), path_(std::move(path)) {
  const std::wstring target = path_;
  save_fn_ = [target](const phrasecore::Library& lib, std::wstring* err) {
    return SaveLibraryAtomic(target, lib, err);
  };
  RecomputeVisible();
}

const phrasecore::Library& Session::library() const { return library_; }

const std::vector<const phrasecore::Phrase*>& Session::visible() const { return visible_; }

const std::wstring& Session::last_error() const { return last_error_; }

const std::wstring& Session::path() const { return path_; }

bool Session::ImportLibrary(const phrasecore::Library& incoming,
                             phrasecore::LibraryMergeStats* stats) {
  phrasecore::LibraryMergeStats local;
  // Mutate：op 失败或写盘失败都会把 library_ 回滚成快照 ⇒ 现有库不受影响。
  const bool ok = Mutate([&]() {
    phrasecore::LibraryMergeStats s;
    if (!phrasecore::MergeLibrary(&library_, incoming, &s)) return false;
    local = s;
    return true;
  });
  if (ok && stats != nullptr) *stats = local;
  return ok;
}

void Session::SetSaveFn(SaveFn fn) { save_fn_ = std::move(fn); }

void Session::SetSelectedCategory(int64_t category_id) {
  selected_category_ = category_id;
  RecomputeVisible();  // 只改视图状态，不写盘
}

void Session::SetSearch(const std::wstring& query) {
  search_ = query;
  RecomputeVisible();  // 只改视图状态，不写盘
}

bool Session::AddPhrase(const std::wstring& content, const std::wstring& code,
                         int64_t category_id) {
  return Mutate([&]() {
    // phrasecore::Library::AddPhrase 没有 code 参数，必须在添加后自行写入。
    phrasecore::Phrase& phrase = library_.AddPhrase(content, category_id);
    phrase.code = code;
    return true;
  });
}

bool Session::UpdatePhrase(int64_t id, const std::wstring& content,
                            const std::wstring& code) {
  return Mutate([&]() { return library_.UpdatePhrase(id, content, code); });
}

bool Session::DeletePhrase(int64_t id) {
  return Mutate([&]() { return library_.DeletePhrase(id); });
}

bool Session::MovePhrase(int64_t id, int64_t category_id) {
  return Mutate([&]() { return library_.MovePhrase(id, category_id); });
}

bool Session::AddCategory(const std::wstring& name, int64_t parent_id) {
  return Mutate([&]() {
    library_.AddCategory(name, parent_id);
    return true;
  });
}

bool Session::RenameCategory(int64_t id, const std::wstring& name) {
  return Mutate([&]() { return library_.RenameCategory(id, name); });
}

bool Session::DeleteCategory(int64_t id) {
  return Mutate([&]() { return library_.DeleteCategory(id); });
}

bool Session::ReorderPhrases(int64_t category_id, const std::vector<int64_t>& ordered_ids) {
  // D-5：搜索态守卫必须前置在 Mutate **之前**。Mutate 内部 op 失败会把 last_error_
  // 覆盖成 L"operation failed"，写盘失败覆盖成 save failed；若守卫放在 op 里，
  // 「被守卫拦下」与「被 phrase-core 以排列非法拒掉」在可观测面上无法区分。
  // 返回 false 但不进 Mutate：库未被改动，visible_ 里的指针仍有效，无需重算。
  if (!search_.empty()) {
    last_error_ = Tr(L"搜索状态下不能排序");
    return false;
  }
  return Mutate([&]() { return library_.ReorderPhrases(category_id, ordered_ids); });
}

bool Session::ReorderAllPhrases(const std::vector<int64_t>& ordered_ids) {
  // 与 ReorderPhrases 同构：搜索态守卫前置在 Mutate 之前（D-5）。
  if (!search_.empty()) {
    last_error_ = Tr(L"搜索状态下不能排序");
    return false;
  }
  return Mutate([&]() { return library_.ReorderAllPhrases(ordered_ids); });
}

bool Session::ReorderCategories(int64_t parent_id, const std::vector<int64_t>& ordered_ids) {
  // D-3：分类重排**不加**搜索态守卫。search_ 只影响 visible() 这一短语集合
  // （见 RecomputeVisible），分类树在搜索态下仍是全量结构，重排同级分类的 sort
  // 既不依赖也不改变当前搜索结果集。
  return Mutate([&]() { return library_.ReorderCategories(parent_id, ordered_ids); });
}

bool Session::Mutate(const std::function<bool()>& op) {
  const phrasecore::Library snapshot = library_;
  if (!op()) {
    library_ = snapshot;
    last_error_ = L"operation failed";
    RecomputeVisible();  // 回滚后 visible 里的指针已失效，必须重算
    return false;
  }

  std::wstring err;
  if (!save_fn_(library_, &err)) {
    library_ = snapshot;
    last_error_ = err.empty() ? std::wstring(L"save failed") : err;
    RecomputeVisible();  // 回滚后 visible 里的指针已失效，必须重算
    return false;
  }

  RecomputeVisible();
  return true;
}

void Session::RecomputeVisible() {
  if (!search_.empty()) {
    visible_ = phrasecore::SearchPhrases(library_, search_, -1);
  } else {
    visible_ = phrasecore::SearchPhrases(library_, std::wstring(), selected_category_);
  }
}

}  // namespace fluxmanager
