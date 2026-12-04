#include "fluxmanager/Cli.h"

#include <cstddef>

namespace fluxmanager {
namespace {

// 形如 "--xxx" 的 token：视为下一个选项，而不是前一个选项的值。
bool LooksLikeOption(const std::wstring& token) {
  return token.size() >= 2 && token[0] == L'-' && token[1] == L'-';
}

ParseResult Fail(std::wstring* error, const std::wstring& message) {
  if (error != nullptr) *error = message;
  return ParseResult::Error;
}

}  // namespace

ParseResult ParseCommandLine(const std::vector<std::wstring>& args, Options* out,
                             std::wstring* error) {
  if (error != nullptr) error->clear();
  Options parsed;

  // --help 优先级最高：先整体扫描，命中即返回，不判其它参数（含缺值/重复/互斥）。
  for (const std::wstring& arg : args) {
    if (arg == L"--help") {
      parsed.help = true;
      if (out != nullptr) *out = parsed;
      return ParseResult::Help;
    }
  }

  bool seen_data_dir = false;
  bool seen_import = false;
  bool seen_export = false;

  for (std::size_t i = 0; i < args.size(); ++i) {
    const std::wstring& arg = args[i];
    bool* seen = nullptr;
    std::wstring* target = nullptr;
    if (arg == L"--data-dir") {
      seen = &seen_data_dir;
      target = &parsed.data_dir;
    } else if (arg == L"--import") {
      seen = &seen_import;
      target = &parsed.import_path;
    } else if (arg == L"--export") {
      seen = &seen_export;
      target = &parsed.export_path;
    } else {
      return Fail(error, L"unknown option (expected --data-dir, --import, --export or --help)");
    }

    if (*seen) return Fail(error, L"duplicate option " + arg);
    *seen = true;

    if (i + 1 >= args.size() || LooksLikeOption(args[i + 1]) || args[i + 1].empty()) {
      return Fail(error, L"missing value for " + arg);
    }
    *target = args[++i];
  }

  if (!parsed.import_path.empty() && !parsed.export_path.empty()) {
    return Fail(error, L"--import and --export are mutually exclusive");
  }

  if (out != nullptr) *out = parsed;
  return ParseResult::Ok;
}

}  // namespace fluxmanager
