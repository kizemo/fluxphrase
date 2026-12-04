#pragma once

// 命令行契约（M2-D10）：--data-dir / --import / --export。
// 纯逻辑：不读环境、不碰文件系统、不写控制台，便于无窗口单测。
// 参数 vector 不含 argv[0]。错误文本一律 ASCII（headless 标准输出只打 ASCII）。

#include <string>
#include <vector>

namespace fluxmanager {

enum class ParseResult {
  Ok,     // 合法，可继续启动
  Help,   // 请求 --help（优先级最高，其余参数不判）
  Error,  // 参数错误，退出码 2
};

struct Options {
  bool help = false;
  std::wstring data_dir;     // --data-dir <dir>：config.yaml 与 phrases.yaml 都放这里
  std::wstring import_path;  // --import <file>
  std::wstring export_path;  // --export <file>
};

// 规则：未知参数 / 重复参数 / 缺值 / 空值 / --import 与 --export 同时出现 ⇒ Error；
// 任一位置出现 --help ⇒ Help（不校验其它参数）。out/error 允许传 nullptr。
ParseResult ParseCommandLine(const std::vector<std::wstring>& args, Options* out,
                             std::wstring* error);

}  // namespace fluxmanager
