#pragma once

// 设置卡：上屏方式 / 日志级别下拉 + 热键 / 数据目录只读展示。
// 自建模态循环；保存只填 result，应用责任在 main（本对话框不写盘）。

#include <windows.h>

#include <string>

#include "fluxconfig/Config.h"

namespace fluxphrase::app {

struct SettingsDialogResult {
  bool accepted = false;
  std::wstring inject_mode;                 // "clipboard" / "sendinput"
  fluxphrase::config::LogLevel log_level = fluxphrase::config::LogLevel::kError;
};

bool ShowSettingsDialog(HWND owner, int dpi, const fluxphrase::config::Config& cfg,
                        const std::wstring& data_dir, SettingsDialogResult* out);

}  // namespace fluxphrase::app
