// FluxPhrase M1 入口。顺序固定：--help → 单实例 → 配置 → 日志 → 托盘宿主 + 消息循环。
// SubSystem=Windows（EntryPointName=wWinMainCRTStartup），无控制台；
// --help 优先附着父进程控制台输出用法，无控制台时退化为弹窗。

#include <windows.h>
#include <shellapi.h>

#include <cwchar>
#include <string>

#include "TrayHost.h"
#include "fluxconfig/Config.h"
#include "fluxlogging/Logging.h"
#include "fluxtray/Tray.h"

namespace {

constexpr wchar_t kUsage[] =
    L"FluxPhrase — 系统级短语宿主（M1：托盘常驻）\r\n"
    L"\r\n"
    L"用法:\r\n"
    L"  FluxPhrase.exe          启动并常驻托盘（单实例；已有实例时静默退出，退出码 0）\r\n"
    L"  FluxPhrase.exe --help   显示本帮助并退出（退出码 0）\r\n"
    L"\r\n"
    L"配置: %APPDATA%\\FluxPhrase\\config.yaml\r\n"
    L"      log_level: debug/info/warn/error（默认 error；改配置需重启生效）\r\n"
    L"日志: %LOCALAPPDATA%\\FluxPhrase\\logs\\fluxphrase.log\r\n";

bool WantsHelp(PWSTR cmd_line) {
  int argc = 0;
  LPWSTR* argv = CommandLineToArgvW(cmd_line, &argc);
  if (argv == nullptr) return false;
  bool help = false;
  for (int i = 0; i < argc; ++i) {
    if (lstrcmpW(argv[i], L"--help") == 0) {
      help = true;
      break;
    }
  }
  LocalFree(argv);
  return help;
}

void PrintUsage() {
  if (AttachConsole(ATTACH_PARENT_PROCESS)) {
    const HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD written = 0;
    WriteConsoleW(out, kUsage, static_cast<DWORD>(std::wcslen(kUsage)), &written, nullptr);
    FreeConsole();
  } else {
    MessageBoxW(nullptr, kUsage, L"FluxPhrase", MB_OK | MB_ICONINFORMATION);
  }
}

}  // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR cmd_line, int) {
  using namespace fluxphrase;

  // 0) --help：纯查询，不建目录/文件、不取单实例锁；已有实例在跑时也可用。
  if (WantsHelp(cmd_line)) {
    PrintUsage();
    return 0;
  }

  // 1) 单实例判断最先：否则第二实例会先建目录/写配置。
  tray::SingleInstanceGuard guard;
  std::wstring err;
  if (!guard.Acquire(&err)) {
    // D1：静默退出码 0，但写一行日志（Task 6 验收查找「检测到已有实例」）。
    // 只开日志、不碰配置写入；级别固定 error，保证该行任何配置下都落盘。
    logging::Logger second;
    second.Open(logging::DefaultLogPath(), logging::Level::kError);
    std::wstring msg = L"检测到已有实例，静默退出（退出码 0）";
    if (!err.empty()) {
      msg += L"；";
      msg += err;
    }
    second.Write(logging::Level::kError, msg);
    return 0;
  }

  // 2) 配置：缺失 ⇒ SaveConfig 写默认；损坏（文件存在但 Load 失败）⇒ BackupAndWriteDefault。
  config::Config cfg;
  const std::wstring cfg_path = config::DefaultConfigPath();
  if (!cfg_path.empty()) {  // 取不到 APPDATA 时返回空串：跳过读写，用内存默认值
    if (!config::LoadConfig(cfg_path, cfg)) {
      if (GetFileAttributesW(cfg_path.c_str()) != INVALID_FILE_ATTRIBUTES) {
        config::BackupAndWriteDefault(cfg_path, cfg);
      } else {
        config::SaveConfig(cfg_path, cfg);
      }
    }
  }

  // 3) 日志：级别来自配置（默认 error，D6）。
  // 实际 API：ParseLevel(text, Level* out) 返回 bool（brief 草图的 bool* 第二参不编译）。
  logging::Logger logger;
  logging::Level level = logging::Level::kError;
  {
    logging::Level parsed = logging::Level::kError;
    if (logging::ParseLevel(config::LogLevelName(cfg.log_level), &parsed)) level = parsed;
  }
  logger.Open(logging::DefaultLogPath(), level);
  logger.Write(level, L"FluxPhrase 启动，单实例已获取");

  // 4) 托盘宿主 + 消息循环。
  app::TrayHost host;
  if (!host.Start(&err)) {
    logger.Write(logging::Level::kError, L"托盘宿主启动失败: " + err);
    return 3;
  }
  logger.Write(level, L"托盘图标已注册");
  const int rc = host.Run();
  logger.Write(level, L"FluxPhrase 退出");
  return rc;
}
