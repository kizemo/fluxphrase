#include "fluxconfig/I18n.h"
#include "fluxmanager/DialogLogic.h"

#include <cwctype>

namespace fluxmanager {

namespace {

bool IsTrimSpace(wchar_t ch) {
  return std::iswspace(static_cast<wint_t>(ch)) != 0 || ch == L'\u3000';
}

void SetMessage(std::wstring* message, const wchar_t* text) {
  if (message != nullptr) *message = text;
}

}  // namespace

std::wstring Trim(const std::wstring& text) {
  size_t begin = 0;
  size_t end = text.size();
  while (begin < end && IsTrimSpace(text[begin])) ++begin;
  while (end > begin && IsTrimSpace(text[end - 1])) --end;
  return text.substr(begin, end - begin);
}

FieldError ValidatePhraseText(const std::wstring& text, std::wstring* message) {
  if (Trim(text).empty()) {
    SetMessage(message, Tr(L"短语内容不能为空。"));
    return FieldError::EmptyContent;
  }
  return FieldError::None;
}

FieldError ValidateCode(const std::wstring& code, std::wstring* message) {
  for (const wchar_t ch : code) {
    if (ch == L'\r' || ch == L'\n') {
      SetMessage(message, Tr(L"编码不能包含换行。"));
      return FieldError::MultilineContent;
    }
  }
  return FieldError::None;
}

FieldError ValidateCategoryName(const std::wstring& name, std::wstring* message) {
  if (Trim(name).empty()) {
    SetMessage(message, Tr(L"分类名称不能为空。"));
    return FieldError::EmptyCategoryName;
  }
  return FieldError::None;
}

bool IsDuplicateCategoryName(const phrasecore::Library& library, int64_t parent_id,
                             const std::wstring& name, int64_t exclude_id) {
  const std::wstring wanted = Trim(name);
  for (const phrasecore::Category& category : library.categories) {
    if (category.parent_id != parent_id) continue;
    if (category.id == exclude_id) continue;
    if (Trim(category.name) == wanted) return true;
  }
  return false;
}

std::vector<int64_t> MoveWithin(const std::vector<int64_t>& ids, int64_t id, int direction) {
  if (direction != -1 && direction != 1) return ids;
  size_t index = ids.size();
  for (size_t i = 0; i < ids.size(); ++i) {
    if (ids[i] == id) {
      index = i;
      break;
    }
  }
  if (index == ids.size()) return ids;

  const int64_t target = static_cast<int64_t>(index) + direction;
  if (target < 0 || target >= static_cast<int64_t>(ids.size())) return ids;

  std::vector<int64_t> moved = ids;
  std::swap(moved[index], moved[static_cast<size_t>(target)]);
  return moved;
}

}  // namespace fluxmanager
