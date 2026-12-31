#pragma once

// 设置卡：上屏方式 / 日志级别下拉 + 全局热键捕获 + 数据目录只读展示。
// 自建模态循环；保存只填 result，应用责任在 main（本对话框不写盘）。

#include <windows.h>

#include <functional>
#include <string>

#include "fluxconfig/Config.h"

namespace fluxphrase::app {

// 全局热键可用性探测：true = 该组合键可用；false = 不可用，原因写进 *error。
// 由 main 接线到 TrayHost::TestHotkey（真注册一次再注销，能识别其它程序占用）。
using HotkeyTestFn = std::function<bool(const std::wstring&, std::wstring*)>;

// 「数据」页的四个动作。
enum class DataAction {
  kNone,
  kExportLibrary,    // 导出短语库（只含短语）
  kImportLibrary,    // 导入短语库（只合并短语，不动设置）
  kExportMigration,  // 导出整机迁移包（短语 + 设置）
  kImportMigration,  // 导入整机迁移包（短语 + 设置一起恢复）
};

// 数据页回调的上下文：整机迁移包导入会把旧机器的设置一起恢复，
// 回调把恢复后的设置写回 *context（refreshed_changed = true）；
// 设置卡随即把各控件刷成新值 —— 否则用户随后点「保存」会用旧字段覆盖新设置。
struct DataActionContext {
  bool refreshed_changed = false;
  fluxphrase::config::Config refreshed;
};

// 数据页回调：owner = 发起动作的窗口（文件对话框 / 提示框的父窗口）。
using DataActionFn = std::function<void(DataAction, HWND owner, DataActionContext*)>;

struct SettingsDialogResult {
  bool accepted = false;
  std::wstring inject_mode;                 // "clipboard" / "sendinput"
  fluxphrase::config::LogLevel log_level = fluxphrase::config::LogLevel::kError;
  std::wstring hotkey;                      // 全局热键文本（"Alt+."）
  // 界面语言："auto"（跟随系统）/ "zh-CN" / "en-US"。
  std::wstring language;
  bool autostart = true;           // 开机启动开关（默认开启）
  // 关于页手动检查更新：下载校验通过并已启动安装程序 ⇒ 调用方应退出主进程，
  // 让安装程序覆盖程序文件。
  bool exit_for_update = false;
};

// hotkey_active：打开设置卡时，当前全局热键是否真的注册成功。
//  false（被别的程序占用）⇒ 卡内直接红字提醒。
// data_action：「数据」页四个动作的实现（由 main 接线到真实文件读写）。
bool ShowSettingsDialog(HWND owner, int dpi, const fluxphrase::config::Config& cfg,
                        const std::wstring& data_dir,
                        const HotkeyTestFn& hotkey_test,
                        const DataActionFn& data_action,
                        bool hotkey_active,
                        SettingsDialogResult* out);

}  // namespace fluxphrase::app
