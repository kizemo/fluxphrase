#include "harness.h"

#include <cstdint>
#include <string>
#include <vector>

#include "fluxmanager/DialogLogic.h"
#include "phrasecore/Model.h"

TEST_CASE(validate_phrase_requires_content) {
  std::wstring msg;
  CHECK(fluxmanager::ValidatePhraseText(L"   ", &msg) == fluxmanager::FieldError::EmptyContent);
  CHECK(!msg.empty());
  CHECK(fluxmanager::ValidatePhraseText(L"  你好  ", &msg) == fluxmanager::FieldError::None);
  CHECK(fluxmanager::Trim(L"  你好  ") == L"你好");
}

TEST_CASE(validate_code_rejects_newline) {
  std::wstring msg;
  CHECK(fluxmanager::ValidateCode(L"ni\nhao", &msg) == fluxmanager::FieldError::MultilineContent);
  CHECK(fluxmanager::ValidateCode(L"ni hao", &msg) == fluxmanager::FieldError::None);
  CHECK(fluxmanager::ValidateCode(L"", &msg) == fluxmanager::FieldError::None);
}

TEST_CASE(validate_category_name_rejects_empty_and_duplicate) {
  phrasecore::Library lib;
  lib.AddCategory(L"问候", 0);
  std::wstring msg;
  CHECK(fluxmanager::ValidateCategoryName(L"  ", &msg) == fluxmanager::FieldError::EmptyCategoryName);
  CHECK(fluxmanager::IsDuplicateCategoryName(lib, 0, L"问候", 0));
  CHECK(!fluxmanager::IsDuplicateCategoryName(lib, 0, L"工作", 0));
}

TEST_CASE(move_within_handles_boundaries) {
  const std::vector<int64_t> ids{5, 6, 7};
  CHECK(fluxmanager::MoveWithin(ids, 5, -1) == ids);           // 顶部不动
  CHECK(fluxmanager::MoveWithin(ids, 7, +1) == ids);           // 底部不动
  CHECK(fluxmanager::MoveWithin(ids, 6, -1) == (std::vector<int64_t>{6, 5, 7}));
  CHECK(fluxmanager::MoveWithin(ids, 6, +1) == (std::vector<int64_t>{5, 7, 6}));
  CHECK(fluxmanager::MoveWithin(ids, 99, +1) == ids);          // 不存在不动
}
