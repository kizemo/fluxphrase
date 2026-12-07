#pragma once

// app 层的日志出口：main 打开日志后把 logger 指针挂进来，
// 之后各模块用 LogToApp() 写日志；未挂上时是安全空操作。

#include <string>

#include "fluxlogging/Logging.h"

namespace fluxphrase::app {

inline logging::Logger*& AppLoggerSlot() {
  static logging::Logger* logger = nullptr;
  return logger;
}

inline void SetAppLogger(logging::Logger* logger) { AppLoggerSlot() = logger; }

inline logging::Logger* AppLogger() { return AppLoggerSlot(); }

inline void LogToApp(logging::Level level, const std::wstring& message) {
  logging::Logger* logger = AppLogger();
  if (logger != nullptr) logger->Write(level, message);
}

}  // namespace fluxphrase::app
