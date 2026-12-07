#pragma once
#include <string>

namespace fluxphrase::config {

// 日志级别；正式版默认错误级（spec §204）。
enum class LogLevel { kDebug = 0, kInfo = 1, kWarn = 2, kError = 3 };

// config.yaml 的内存表示。字段默认值同时是"缺字段 / 坏字段"的回落值。
struct Config {
  int version = 1;
  LogLevel log_level = LogLevel::kError;    // 正式版默认错误级（spec §204）
  std::wstring hotkey = L"Alt+.";           // M3 消费
  std::wstring inject_mode = L"clipboard";  // M4 消费
  // 逐字输入（sendinput）时每个字符的延时毫秒（0~100）：防目标应用输入队列被塞爆掉字。
  int sendinput_delay_ms = 3;
  // 界面语言："auto"（跟随系统，默认）/ "zh-CN" / "en-US"。
  std::wstring language = L"auto";
  bool autostart = true;                    // 开机启动（HKCU Run，默认开启）
  int panel_x = -1;                         // M3 面板位置记忆
  int panel_y = -1;
};

// 大小写不敏感匹配 debug/info/warn/error；非法值时 *ok=false 且返回 kError。
LogLevel ParseLogLevel(const std::wstring& text, bool* ok);

// "debug"/"info"/"warn"/"error"
const wchar_t* LogLevelName(LogLevel level);

// %APPDATA%\FluxPhrase；取不到时返回空串（调用方须处理）。
std::wstring DefaultConfigDir();

// 默认数据目录（1.0.0 起）：程序所在目录（安装目录）。
// 该目录不可写（例如装在 Program Files 且未授权）时回落 DefaultConfigDir()。
// 用户数据（config.yaml / phrases.yaml）与程序本体同目录，卸载时可选择保留。
std::wstring DefaultDataDir();

// %APPDATA%\FluxPhrase\config.yaml；目录取不到时返回空串。
std::wstring DefaultConfigPath();

// 读配置：文件缺失 / YAML 解析失败 / version != 1 ⇒ out 取默认值并返回 false；
// 单个字段非法 ⇒ 只有该字段回落默认值，整体仍返回 true。
bool LoadConfig(const std::wstring& path, Config& out);

// 写配置：先序列化再截断目标文件，写完 flush+close 才算成功。
bool SaveConfig(const std::wstring& path, const Config& cfg);

// 把损坏文件另存为 <path>.corrupt-<时间戳>，再写入 cfg。
bool BackupAndWriteDefault(const std::wstring& path, const Config& cfg);

}  // namespace fluxphrase::config
