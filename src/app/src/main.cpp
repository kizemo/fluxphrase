// FluxPhrase M2 入口。顺序固定：--help → 单实例 → 命令行 → 配置 → 日志 → 库 → 托盘宿主 + 消息循环。
// SubSystem=Windows（EntryPointName=wWinMainCRTStartup），无控制台；
// --help 优先附着父进程控制台输出用法，无控制台时退化为弹窗。

#include <windows.h>
#include <shellapi.h>

#include <cwchar>
#include <string>
#include <vector>

#include "ManagerWindow.h"
#include "SettingsDialog.h"
#include "TrayHost.h"
#include "fluxconfig/Config.h"
#include "fluxconfig/Hotkey.h"
#include "fluxlogging/Logging.h"
#include "fluxmanager/Cli.h"
#include "fluxmanager/Paths.h"
#include "fluxmanager/Session.h"
#include "fluxtray/Tray.h"
#include "phrasecore/Model.h"

namespace {

constexpr wchar_t kUsage[] =
    L"FluxPhrase — 系统级短语宿主（M2：管理器窗口）\r\n"
    L"\r\n"
    L"用法:\r\n"
    L"  FluxPhrase.exe                   启动并常驻托盘（单实例；已有实例时静默退出，退出码 0）\r\n"
    L"  FluxPhrase.exe --data-dir <目录> 使用指定目录下的 config.yaml 与 phrases.yaml\r\n"
    L"  FluxPhrase.exe --help            显示本帮助并退出（退出码 0）\r\n"
    L"\r\n"
    L"配置: %APPDATA%\\FluxPhrase\\config.yaml\r\n"
    L"      log_level: debug/info/warn/error（默认 error；设置卡保存后即时生效）\r\n"
    L"日志: %LOCALAPPDATA%\\FluxPhrase\\logs\\fluxphrase.log\r\n";

// 真实命令行参数（不含 argv[0]，符合 ParseCommandLine 契约）。
// 必须走 GetCommandLineW()：wWinMain 的 lpCmdLine 已经去掉程序名，
// 再按「跳过 argv[0]」处理会吞掉首个真实参数（--data-dir <目录> 退化成只剩目录，
// 进而被 ParseCommandLine 判为 unknown option）。
std::vector<std::wstring> CommandLineArgs() {
  std::vector<std::wstring> args;
  int argc = 0;
  LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
  if (argv == nullptr) return args;
  for (int i = 1; i < argc; ++i) args.emplace_back(argv[i]);
  LocalFree(argv);
  return args;
}

bool WantsHelp(const std::vector<std::wstring>& args) {
  for (const std::wstring& arg : args) {
    if (arg == L"--help") return true;
  }
  return false;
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

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR /*cmd_line*/, int) {
  using namespace fluxphrase;

  // 命令行参数只解析一次，--help 与后续 ParseCommandLine 共用。
  const std::vector<std::wstring> args = CommandLineArgs();

  // 0) --help：纯查询，不建目录/文件、不取单实例锁；已有实例在跑时也可用。
  if (WantsHelp(args)) {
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

  // 2) 命令行：--data-dir 决定配置/短语库位置；--import/--export 由 Task 7 接线。
  fluxmanager::Options opts;
  {
    std::wstring cli_error;
    const fluxmanager::ParseResult parsed =
        fluxmanager::ParseCommandLine(args, &opts, &cli_error);
    if (parsed == fluxmanager::ParseResult::Help) {
      PrintUsage();
      return 0;
    }
    if (parsed == fluxmanager::ParseResult::Error) {
      MessageBoxW(nullptr, cli_error.c_str(), L"FluxPhrase", MB_OK | MB_ICONERROR);
      return 2;
    }
  }

  // 3) 配置：缺失 ⇒ SaveConfig 写默认；损坏（文件存在但 Load 失败）⇒ BackupAndWriteDefault。
  config::Config cfg;
  const std::wstring cfg_path = opts.data_dir.empty()
                                    ? config::DefaultConfigPath()
                                    : fluxmanager::JoinPath(opts.data_dir, L"config.yaml");
  if (!cfg_path.empty()) {  // 取不到 APPDATA 时返回空串：跳过读写，用内存默认值
    if (!config::LoadConfig(cfg_path, cfg)) {
      if (GetFileAttributesW(cfg_path.c_str()) != INVALID_FILE_ATTRIBUTES) {
        config::BackupAndWriteDefault(cfg_path, cfg);
      } else {
        config::SaveConfig(cfg_path, cfg);
      }
    }
  }

  // 全局热键：配置优先，缺省 Alt+.（设置卡里可改）。
  std::wstring hotkey_text =
      cfg.hotkey.empty() ? std::wstring(config::DefaultHotkeyText()) : cfg.hotkey;

  // 4) 日志：级别来自配置（默认 error，D6）。
  // 实际 API：ParseLevel(text, Level* out) 返回 bool（brief 草图的 bool* 第二参不编译）。
  logging::Logger logger;
  logging::Level level = logging::Level::kError;
  {
    logging::Level parsed = logging::Level::kError;
    if (logging::ParseLevel(config::LogLevelName(cfg.log_level), &parsed)) level = parsed;
  }
  logger.Open(logging::DefaultLogPath(), level);
  logger.Write(level, L"FluxPhrase 启动，单实例已获取");

  // 5) 短语库：缺文件视为空库（不备份、不写盘）；损坏则备份后按空库继续。
  std::wstring lib_path;
  if (!opts.data_dir.empty()) {
    lib_path = fluxmanager::JoinPath(opts.data_dir, L"phrases.yaml");
  } else if (!cfg_path.empty()) {
    lib_path = fluxmanager::PhrasesPathFor(cfg_path);
  } else {
    lib_path = L"phrases.yaml";
  }
  phrasecore::Library library;
  if (GetFileAttributesW(lib_path.c_str()) != INVALID_FILE_ATTRIBUTES) {
    if (!phrasecore::LoadLibrary(lib_path, library)) {
      phrasecore::BackupCorruptFile(lib_path);
      library = phrasecore::Library{};
      logger.Write(level, L"短语库解析失败，已备份并回退空库: " + lib_path);
    }
  }
  fluxmanager::Session session(library, lib_path);

  // 6) 管理器窗口：懒创建；托盘「管理编辑器」/ 双击图标时显示。
  app::ManagerWindow manager;
  manager.SetSession(&session);
  manager.SetInjectMode(cfg.inject_mode);

  // 7) 托盘宿主 + 消息循环。
  app::TrayHost host;
  host.SetOnOpenManager([&manager]() {
    std::wstring window_error;
    if (!manager.Show(GetModuleHandleW(nullptr), &window_error)) {
      MessageBoxW(nullptr, window_error.c_str(), L"FluxPhrase", MB_OK | MB_ICONERROR);
    }
  });

  // 设置卡：管理器设置按钮（1401）与托盘「设置」菜单共用；保存后即时生效。
  auto open_settings = [&]() {
    app::SettingsDialogResult res;
    const std::wstring dir = opts.data_dir.empty() ? config::DefaultConfigDir() : opts.data_dir;
    // 热键探测：真注册一次再注销，能识别「被别的程序占用」。
    const app::HotkeyTestFn test_hotkey = [&host](const std::wstring& text,
                                                   std::wstring* error) {
      std::wstring err;
      const app::HotkeyStatus st = host.TestHotkey(text, &err);
      if (st != app::HotkeyStatus::kOk) {
        if (error != nullptr) *error = err;
        return false;
      }
      return true;
    };
    if (!app::ShowSettingsDialog(manager.hwnd(), manager.dpi(), cfg, dir, test_hotkey,
                                 host.hotkey_active(), &res)) {
      return;
    }
    cfg.inject_mode = res.inject_mode;
    cfg.log_level = res.log_level;
    // 换全局热键：应用失败（被别人抢走）⇒ 保留原热键并弹窗 + 气泡提醒。
    const std::wstring new_hotkey = res.hotkey.empty() ? hotkey_text : res.hotkey;
    if (new_hotkey != hotkey_text) {
      std::wstring hotkey_error;
      const app::HotkeyStatus st = host.ApplyHotkey(new_hotkey, &hotkey_error);
      if (st != app::HotkeyStatus::kOk) {
        MessageBoxW(manager.hwnd(),
                     (L"无法应用新的全局热键 " + new_hotkey + L"：\n" + hotkey_error +
                      L"\n\n原热键 " + hotkey_text + L" 保持不变。")
                         .c_str(),
                     L"快捷键未生效", MB_OK | MB_ICONWARNING);
        host.NotifyHotkeyConflict(new_hotkey);
      } else {
        hotkey_text = new_hotkey;
        cfg.hotkey = new_hotkey;
        manager.SetHotkeyText(new_hotkey);
      }
    }
    if (!cfg_path.empty()) config::SaveConfig(cfg_path, cfg);
    manager.SetInjectMode(cfg.inject_mode);
    logging::Level parsed = logging::Level::kError;
    if (logging::ParseLevel(config::LogLevelName(cfg.log_level), &parsed)) logger.SetMinLevel(parsed);
  };
  manager.SetOnOpenSettings(open_settings);
  host.SetOnOpenSettings(open_settings);
  host.SetOnToggleManager([&manager]() {
    std::wstring e;
    manager.ToggleVisible(GetModuleHandleW(nullptr), &e);
  });
  if (!host.Start(&err)) {
    logger.Write(logging::Level::kError, L"托盘宿主启动失败: " + err);
    return 3;
  }
  // 全局热键：默认 Alt+.（设置卡里可改）。被别的程序占用 ⇒ 气泡提醒 + 日志。
  {
    std::wstring hotkey_error;
    const app::HotkeyStatus st = host.ApplyHotkey(hotkey_text, &hotkey_error);
    if (st != app::HotkeyStatus::kOk) {
      logger.Write(level, L"全局热键未生效（" + hotkey_text + L"）：" + hotkey_error);
      host.NotifyHotkeyConflict(hotkey_text);
    }
  }
  manager.SetHotkeyText(hotkey_text);
  logger.Write(level, L"托盘图标已注册");

  // 探针可见性：给了 --data-dir 且未要求导入/导出时，启动即显示管理器窗口。
  // Task 7 的 headless 分支（--import/--export）必须优先于此。
  if (!opts.data_dir.empty() && opts.import_path.empty() && opts.export_path.empty()) {
    std::wstring window_error;
    if (!manager.Show(GetModuleHandleW(nullptr), &window_error)) {
      logger.Write(logging::Level::kError, L"管理器窗口创建失败: " + window_error);
    }
  }

  const int rc = host.Run();
  logger.Write(level, L"FluxPhrase 退出");
  return rc;
}
