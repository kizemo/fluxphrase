#include "harness.h"
#include <string>
#include <vector>

#include "fluxmanager/Cli.h"

TEST_CASE(cli_data_dir_is_parsed) {
  std::vector<std::wstring> args{L"--data-dir", L"C:\\tmp\\fp"};
  fluxmanager::Options o;
  std::wstring err;
  CHECK(fluxmanager::ParseCommandLine(args, &o, &err) == fluxmanager::ParseResult::Ok);
  CHECK(o.data_dir == L"C:\\tmp\\fp");
  CHECK(o.import_path.empty() && o.export_path.empty());
}

TEST_CASE(cli_missing_value_is_error) {
  std::vector<std::wstring> args{L"--data-dir"};
  fluxmanager::Options o;
  std::wstring err;
  CHECK(fluxmanager::ParseCommandLine(args, &o, &err) == fluxmanager::ParseResult::Error);
  CHECK(!err.empty());
}

TEST_CASE(cli_unknown_flag_is_error) {
  std::vector<std::wstring> args{L"--nope"};
  fluxmanager::Options o;
  std::wstring err;
  CHECK(fluxmanager::ParseCommandLine(args, &o, &err) == fluxmanager::ParseResult::Error);
}

TEST_CASE(cli_import_and_export_are_exclusive) {
  std::vector<std::wstring> args{L"--import", L"a.yaml", L"--export", L"b.yaml"};
  fluxmanager::Options o;
  std::wstring err;
  CHECK(fluxmanager::ParseCommandLine(args, &o, &err) == fluxmanager::ParseResult::Error);
}

TEST_CASE(cli_help_wins_over_other_args) {
  std::vector<std::wstring> args{L"--data-dir", L"C:\\tmp\\fp", L"--help"};
  fluxmanager::Options o;
  std::wstring err;
  CHECK(fluxmanager::ParseCommandLine(args, &o, &err) == fluxmanager::ParseResult::Help);
}

TEST_CASE(cli_duplicate_flag_is_error) {
  std::vector<std::wstring> args{L"--data-dir", L"a", L"--data-dir", L"b"};
  fluxmanager::Options o;
  std::wstring err;
  CHECK(fluxmanager::ParseCommandLine(args, &o, &err) == fluxmanager::ParseResult::Error);
}
