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

std::vector<const phrasecore::Phrase*> Session::visible() const { return visible_; }

const std::wstring& Session::last_error() const { return last_error_; }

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
