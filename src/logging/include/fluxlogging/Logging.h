#pragma once

#include <cstddef>
#include <mutex>
#include <string>

namespace fluxphrase::logging {

// 日志级别；数值越大越严重，Write() 用它与 min_level_ 比较。
enum class Level { kDebug = 0, kInfo = 1, kWarn = 2, kError = 3 };

// 大小写不敏感匹配 debug/info/warn/error；非法值时返回 false 且 *out 置 kError。
// out 允许传 nullptr。
bool ParseLevel(const std::wstring& text, Level* out);

// %LOCALAPPDATA%\FluxPhrase\logs（不带尾分隔符）；取不到时返回空串。
// 纯路径计算：调用它**不会**在磁盘上创建任何目录。
std::wstring DefaultLogDir();

// %LOCALAPPDATA%\FluxPhrase\logs\fluxphrase.log；目录取不到时返回空串。
std::wstring DefaultLogPath();

// 分级 + 滚动文件日志器。
class Logger {
 public:
  Logger();
  ~Logger();

  // 打开日志文件（追加模式；父目录缺失时逐级创建）。
  // 失败返回 false 且**不抛异常**：调用方据此降级为"无日志运行"。
  // max_bytes == 0 表示不滚动；keep 是保留的历史文件份数（0 表示不留备份）。
  bool Open(const std::wstring& path, Level min_level,
            std::size_t max_bytes = 5u * 1024u * 1024u, int keep = 3);

  // 运行期调整级别阈值，立即生效。
  void SetMinLevel(Level level);
  Level min_level() const;

  // 写一行：<本地时间> [级别] <消息>（UTF-8 无 BOM，行尾 \n）。
  // 低于 min_level_ 的消息直接丢弃；未 Open / 已 Close 的 logger 上调用是安全空操作。
  void Write(Level level, const std::wstring& message);

  // 关闭日志：之后的 Write() 是空操作，path() 变回空串。
  void Close();

  // 当前日志路径；未 Open / 已 Close 时是空串。
  // 返回内部引用：调用方不得与 Open/Close 并发使用。
  const std::wstring& path() const;

 private:
  std::wstring path_;
  Level min_level_ = Level::kError;
  std::size_t max_bytes_ = 5u * 1024u * 1024u;
  int keep_ = 3;
  mutable std::mutex mutex_;  // mutable：min_level() 是 const 成员函数
};

}  // namespace fluxphrase::logging
