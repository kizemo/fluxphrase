#include "harness.h"
#include <string>

#include "fluxmanager/Paths.h"

TEST_CASE(paths_phrases_beside_config) {
  CHECK(fluxmanager::PhrasesPathFor(L"C:\\a\\b\\config.yaml") == L"C:\\a\\b\\phrases.yaml");
  CHECK(fluxmanager::PhrasesPathFor(L"D:/data/config.yaml") == L"D:/data/phrases.yaml");
  CHECK(fluxmanager::PhrasesPathFor(L"config.yaml") == L"phrases.yaml");
  CHECK(fluxmanager::JoinPath(L"C:\\a", L"config.yaml") == L"C:\\a\\config.yaml");
  CHECK(fluxmanager::JoinPath(L"C:\\a\\", L"config.yaml") == L"C:\\a\\config.yaml");
}
