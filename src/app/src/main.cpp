// FluxPhrase M2 入口。顺序固定：--help → 单实例 → 命令行 → 配置 → 日志 → 库 → 托盘宿主 + 消息循环。
// SubSystem=Windows（EntryPointName=wWinMainCRTStartup），无控制台；
// --help 优先附着父进程控制台输出用法，无控制台时退化为弹窗。

#include "fluxconfig/I18n.h"
#include <windows.h>
#include <shellapi.h>

#include <cwchar>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "ManagerWindow.h"
#include "TextSender.h"
#include "AppLog.h"
#include "SettingsDialog.h"
#include "TrayHost.h"
#include "fluxconfig/Config.h"
#include "fluxconfig/Hotkey.h"
#include "fluxlogging/Logging.h"
#include "fluxmanager/AtomicFile.h"
#include "fluxmanager/Cli.h"
#include "fluxmanager/ImportExport.h"
#include "fluxmanager/Migration.h"
#include "fluxmanager/Paths.h"
#include "fluxmanager/Session.h"
#include "fluxtray/Tray.h"
#include "phrasecore/LibraryFile.h"
#include "phrasecore/LibraryMerge.h"
#include "phrasecore/Model.h"

namespace {

// --help 在读配置之前处理，语言只能按系统首选语言二选一（配置里的 language 尚未加载）。
constexpr wchar_t kUsageZh[] =
    L"FluxPhrase — 系统级短语宿主（1.1.0：管理器窗口）\r\n"
    L"\r\n"
    L"用法:\r\n"
    L"  FluxPhrase.exe                   启动并常驻托盘（单实例；已有实例时静默退出，退出码 0）\r\n"
    L"  FluxPhrase.exe --data-dir <目录> 使用指定目录下的 config.yaml 与 phrases.yaml\r\n"
    L"  FluxPhrase.exe --help            显示本帮助并退出（退出码 0）\r\n"
    L"\r\n"
    L"配置: <程序目录>\\config.yaml（该目录不可写时回落 %APPDATA%\\FluxPhrase）\r\n"
    L"      log_level: debug/info/warn/error（默认 error；设置卡保存后即时生效）\r\n"
    L"      language: auto/zh-CN/en-US（默认 auto，跟随系统）\r\n"
    L"日志: %LOCALAPPDATA%\\FluxPhrase\\logs\\fluxphrase.log\r\n";

constexpr wchar_t kUsageEn[] =
    L"FluxPhrase - system-wide phrase host (1.1.0: manager window)\r\n"
    L"\r\n"
    L"Usage:\r\n"
    L"  FluxPhrase.exe                   Start and stay in the tray (single instance; exits\r\n"
    L"                                   silently with code 0 if an instance is running)\r\n"
    L"  FluxPhrase.exe --data-dir <dir>  Use config.yaml and phrases.yaml in the given dir\r\n"
    L"  FluxPhrase.exe --help            Show this help and exit (exit code 0)\r\n"
    L"\r\n"
    L"Config: <install dir>\\config.yaml (falls back to %APPDATA%\\FluxPhrase if not writable)\r\n"
    L"        log_level: debug/info/warn/error (default error; applies after saving)\r\n"
    L"        language: auto/zh-CN/en-US (default auto, follows the system)\r\n"
    L"Log:    %LOCALAPPDATA%\\FluxPhrase\\logs\\fluxphrase.log\r\n";

const wchar_t* UsageText() {
  return fluxphrase::i18n::SystemPrefersChinese() ? kUsageZh : kUsageEn;
}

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
  const wchar_t* usage = UsageText();
  if (AttachConsole(ATTACH_PARENT_PROCESS)) {
    const HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD written = 0;
    WriteConsoleW(out, usage, static_cast<DWORD>(std::wcslen(usage)), &written, nullptr);
    FreeConsole();
  } else {
    MessageBoxW(nullptr, usage, L"FluxPhrase", MB_OK | MB_ICONINFORMATION);
  }
}

// T25：开机启动 = HKCU Run 键（per-user，无需管理员）。开 ⇒ 写当前 exe 全路径（带引号）；
// 关 ⇒ 删值。配置加载后与设置卡保存后各同步一次。
void ApplyAutostart(bool enabled) {
  HKEY key = nullptr;
  const LONG rc = RegCreateKeyExW(HKEY_CURRENT_USER,
                                  L"Software\\Microsoft\\Windows\\CurrentVersion\\Run",
                                  0, nullptr, REG_OPTION_NON_VOLATILE, KEY_SET_VALUE,
                                  nullptr, &key, nullptr);
  if (rc != ERROR_SUCCESS || key == nullptr) return;
  if (enabled) {
    wchar_t path[MAX_PATH] = {};
    const DWORD n = GetModuleFileNameW(nullptr, path, MAX_PATH);
    if (n > 0 && n < MAX_PATH) {
      const std::wstring value = L"\"" + std::wstring(path) + L"\"";
      RegSetValueExW(key, L"FluxPhrase", 0, REG_SZ,
                     reinterpret_cast<const BYTE*>(value.c_str()),
                     static_cast<DWORD>((value.size() + 1) * sizeof(wchar_t)));
    }
  } else {
    RegDeleteValueW(key, L"FluxPhrase");
  }
  RegCloseKey(key);
}

// ---- 无界面转移（--import / --export）支撑 ----
// 退出码：0 成功；4 短语库缺失或损坏；5 已有实例在跑（导入抢不到互斥体）；
//         6 来件文件读不了 / 不是本程序格式；7 写盘失败。
// 输出只打 ASCII：headless 调用方按行解析，中文会因代码页不同而乱码。
void PrintHeadlessLine(const char* text) {
  static bool attached = false;
  if (!attached) attached = AttachConsole(ATTACH_PARENT_PROCESS) != FALSE;
  if (!attached) return;
  const HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
  if (out == nullptr || out == INVALID_HANDLE_VALUE) return;
  DWORD written = 0;
  WriteConsoleA(out, text, static_cast<DWORD>(lstrlenA(text)), &written, nullptr);
}

// headless 用的配置路径 / 短语库路径（与 GUI 分支同一套推导规则）。
std::wstring ResolveConfigPath(const fluxmanager::Options& opts) {
  if (!opts.data_dir.empty()) return fluxmanager::JoinPath(opts.data_dir, L"config.yaml");
  const std::wstring data_dir = fluxphrase::config::DefaultDataDir();
  if (!data_dir.empty()) return fluxmanager::JoinPath(data_dir, L"config.yaml");
  return std::wstring();
}

std::wstring ResolveLibraryPath(const fluxmanager::Options& opts, const std::wstring& cfg_path) {
  if (!opts.data_dir.empty()) return fluxmanager::JoinPath(opts.data_dir, L"phrases.yaml");
  if (!cfg_path.empty()) return fluxmanager::PhrasesPathFor(cfg_path);
  return L"phrases.yaml";
}

// 无界面导入 / 导出。导入语义 = 合并（空库时原样恢复），现有数据一律不删。
int RunHeadlessTransfer(const fluxmanager::Options& opts) {
  const bool do_import = !opts.import_path.empty();
  const std::wstring cfg_path = ResolveConfigPath(opts);
  const std::wstring lib_path = ResolveLibraryPath(opts, cfg_path);

  if (!do_import) {
    // ---- 导出（只读）----
    if (GetFileAttributesW(lib_path.c_str()) == INVALID_FILE_ATTRIBUTES) {
      PrintHeadlessLine("fluxphrase: export failed, library not found\n");
      return 4;
    }
    phrasecore::Library lib;
    if (!phrasecore::LoadLibrary(lib_path, lib)) {
      PrintHeadlessLine("fluxphrase: export failed, library is corrupted\n");
      return 4;
    }
    // 拒绝把导出副本写回程序自己正在用的库文件。
    if (fluxmanager::SameFilePath(opts.export_path, lib_path)) {
      PrintHeadlessLine("fluxphrase: export failed, target is the live library\n");
      return 7;
    }
    fluxmanager::LibraryExportSummary sum;
    std::wstring err;
    if (!fluxmanager::ExportLibraryToFile(lib, opts.export_path, true, &sum, &err)) {
      PrintHeadlessLine("fluxphrase: export failed, write error\n");
      return 7;
    }
    PrintHeadlessLine("fluxphrase: export ok\n");
    return 0;
  }

  // ---- 导入（写库）----
  // 抢单实例互斥体：已有实例在跑时绝不并发写库。
  fluxphrase::tray::SingleInstanceGuard guard;
  std::wstring guard_err;
  if (!guard.Acquire(&guard_err)) {
    PrintHeadlessLine("fluxphrase: import failed, another instance is running\n");
    return 5;
  }
  // 库文件缺失 ⇒ 空库（首次导入的正常路径）；损坏 ⇒ 明确失败，绝不覆盖用户数据。
  phrasecore::Library current;
  if (GetFileAttributesW(lib_path.c_str()) != INVALID_FILE_ATTRIBUTES) {
    if (!phrasecore::LoadLibrary(lib_path, current)) {
      PrintHeadlessLine("fluxphrase: import failed, library is corrupted\n");
      return 4;
    }
  }
  phrasecore::Library incoming;
  std::wstring parse_err;
  if (!phrasecore::ParseLibraryFile(opts.import_path, &incoming, &parse_err)) {
    PrintHeadlessLine("fluxphrase: import failed, cannot read the incoming file\n");
    return 6;
  }
  phrasecore::Library merged = current;
  phrasecore::LibraryMergeStats stats;
  if (!phrasecore::MergeLibrary(&merged, incoming, &stats)) {
    PrintHeadlessLine("fluxphrase: import failed, merge error\n");
    return 7;
  }
  // 先备份旧库：写盘失败时旧数据仍在。
  if (GetFileAttributesW(lib_path.c_str()) != INVALID_FILE_ATTRIBUTES) {
    std::wstring berr;
    if (fluxmanager::BackupFile(lib_path, &berr).empty()) {
      PrintHeadlessLine("fluxphrase: import failed, backup error\n");
      return 7;
    }
  }
  std::wstring werr;
  if (!fluxmanager::SaveLibraryAtomic(lib_path, merged, &werr)) {
    PrintHeadlessLine("fluxphrase: import failed, write error\n");
    return 7;
  }
  PrintHeadlessLine("fluxphrase: import ok\n");
  return 0;
}

// 读文件原始字节（不存在 / 读失败 ⇒ 空串）。整机迁移包要把 config.yaml 原样打包带走。
std::string ReadFileBytesOrEmpty(const std::wstring& path) {
  if (path.empty()) return std::string();
  std::ifstream f(path, std::ios::binary);
  if (!f) return std::string();
  return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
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

  // 1) 命令行：--data-dir 决定配置/短语库位置；--import/--export 是无界面转移。
  // 必须排在单实例互斥之前：否则应用已在运行时，headless 分支会先撞上互斥体
  // 并以退出码 0 静默退出，看起来像「导入成功」其实是啥也没干。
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

  // 1b) 无界面分支：--import / --export。
  // 导入要抢单实例互斥体（避免与在跑实例同时写库），抢不到 ⇒ 明确报错退出码 5。
  if (!opts.import_path.empty() || !opts.export_path.empty()) {
    return RunHeadlessTransfer(opts);
  }

  // 2) 单实例判断：否则第二实例会先建目录/写配置。
  tray::SingleInstanceGuard guard;
  std::wstring err;
  if (!guard.Acquire(&err)) {
    // D1：静默退出码 0，但写一行日志（Task 6 验收查找「检测到已有实例」）。
    // 只开日志、不碰配置写入；级别固定 error，保证该行任何配置下都落盘。
    logging::Logger second;
    second.Open(logging::DefaultLogPath(), logging::Level::kError);
    std::wstring msg = Tr(L"检测到已有实例，静默退出（退出码 0）");
    if (!err.empty()) {
      msg += Tr(L"；");
      msg += err;
    }
    second.Write(logging::Level::kError, msg);
    return 0;
  }

  // 3) 配置：缺失 ⇒ SaveConfig 写默认；损坏（文件存在但 Load 失败）⇒ BackupAndWriteDefault。
  config::Config cfg;
  // 1.0.0 起程序与用户数据同目录：未给 --data-dir 时优先用 exe 所在目录（不可写才回落 APPDATA，
  // 由 DefaultDataDir 内部判定）。DefaultConfigPath 保留旧语义供既有测试使用。
  std::wstring cfg_path;
  if (!opts.data_dir.empty()) {
    cfg_path = fluxmanager::JoinPath(opts.data_dir, L"config.yaml");
  } else {
    const std::wstring data_dir = config::DefaultDataDir();
    if (!data_dir.empty()) cfg_path = fluxmanager::JoinPath(data_dir, L"config.yaml");
  }
  if (!cfg_path.empty()) {  // 取不到可写目录时返回空串：跳过读写，用内存默认值
    if (!config::LoadConfig(cfg_path, cfg)) {
      if (GetFileAttributesW(cfg_path.c_str()) != INVALID_FILE_ATTRIBUTES) {
        config::BackupAndWriteDefault(cfg_path, cfg);
      } else {
        config::SaveConfig(cfg_path, cfg);
      }
    }
  }

  // T25：开机启动同步（配置加载后）。默认开启 ⇒ 写 HKCU Run 指向当前 exe 全路径。
  ApplyAutostart(cfg.autostart);

  // 语言：配置 auto（默认）⇒ 跟随系统首选语言；zh*/en* ⇒ 显式指定。
  // 必须早于任何 Tr() 取词：后续窗口/日志文案都读当前语言。
  {
    const i18n::Language kSystem = i18n::SystemPreferredLanguage();
    i18n::Language chosen = kSystem;
    const std::wstring& tag = cfg.language;
    if (!tag.empty() && tag != L"auto") {
      bool ok = false;
      const i18n::Language parsed = i18n::ParseLanguageTag(tag, &ok);
      if (ok) chosen = parsed;
    }
    i18n::SetLanguage(chosen);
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
  fluxphrase::app::SetAppLogger(&logger);  // M4 等模块通过 AppLog.h 写日志
  logger.Write(level, Tr(L"FluxPhrase 启动，单实例已获取"));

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
  const ULONGLONG t_lib = GetTickCount64();
  if (GetFileAttributesW(lib_path.c_str()) != INVALID_FILE_ATTRIBUTES) {
    if (!phrasecore::LoadLibrary(lib_path, library)) {
      phrasecore::BackupCorruptFile(lib_path);
      library = phrasecore::Library{};
      logger.Write(level, Tr(L"短语库解析失败，已备份并回退空库: ") + lib_path);
    }
  }
  // M5 计时日志（plan §8 冷启动与搜索响应的归因依据）。
  logger.Write(logging::Level::kInfo,
              Tr(L"[perf] lib_load_ms=") + std::to_wstring(GetTickCount64() - t_lib));
  fluxmanager::Session session(library, lib_path);

  // 6) 管理器窗口：懒创建；托盘「管理编辑器」/ 双击图标时显示。
  app::ManagerWindow manager;
  manager.SetSession(&session);
  manager.SetInjectMode(cfg.inject_mode);
  manager.SetSendInputDelay(cfg.sendinput_delay_ms);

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
    const std::wstring dir = opts.data_dir.empty() ? config::DefaultDataDir() : opts.data_dir;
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
    // 「数据」页四个动作：短语库导入导出（管理器负责文件对话框）+ 整机迁移包（本层负责读写设置）。
    const app::DataActionFn data_action = [&manager, &session, &cfg, &cfg_path, &host, &logger,
                                           &hotkey_text](app::DataAction action, HWND owner,
                                                         app::DataActionContext* ctx) {
      switch (action) {
        case app::DataAction::kExportLibrary:
          manager.ExportLibrary(owner);
          return;
        case app::DataAction::kImportLibrary:
          manager.ImportLibrary(owner);
          return;
        case app::DataAction::kExportMigration: {
          const std::string config_bytes = ReadFileBytesOrEmpty(cfg_path);
          manager.ExportMigrationPackage(owner, config_bytes);
          return;
        }
        case app::DataAction::kImportMigration: {
          std::wstring path;
          if (!manager.ImportMigrationPackage(owner, &path)) return;  // 用户取消
          fluxmanager::MigrationPackage pkg;
          std::wstring perr;
          if (!fluxmanager::ParseMigrationPackageFile(path, &pkg, &perr)) {
            MessageBoxW(owner, (std::wstring(Tr(L"导入迁移包失败")) + L"\n" + perr).c_str(),
                        Tr(L"导入迁移包失败"), MB_OK | MB_ICONERROR);
            return;
          }
          const std::wstring confirm = std::wstring(Tr(L"确认导入整机迁移包")) + L"\n" +
                                       Tr(L"迁移包将覆盖当前设置");
          if (MessageBoxW(owner, confirm.c_str(), Tr(L"确认导入整机迁移包"),
                          MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) != IDYES) {
            return;
          }
          std::wstring summary;
          std::wstring ierr;
          if (!manager.ImportLibraryFromBytes(pkg.library_bytes, &summary, &ierr)) {
            MessageBoxW(owner, (std::wstring(Tr(L"导入迁移包失败")) + L"\n" + ierr).c_str(),
                        Tr(L"导入迁移包失败"), MB_OK | MB_ICONERROR);
            return;
          }
          if (!pkg.config_bytes.empty() && !cfg_path.empty()) {
            std::wstring werr;
            // 覆盖前先备份旧配置：包内配置损坏或写盘失败时，原文件仍可找回。
            std::wstring berr;
            const std::wstring config_backup = fluxmanager::BackupFile(cfg_path, &berr);
            (void)config_backup;
            if (!fluxmanager::WriteFileAtomic(cfg_path, pkg.config_bytes, &werr)) {
              MessageBoxW(owner, (std::wstring(Tr(L"导入迁移包失败")) + L"\n" + werr).c_str(),
                          Tr(L"导入迁移包失败"), MB_OK | MB_ICONERROR);
              return;
            }
            config::Config restored;
            if (!config::LoadConfig(cfg_path, restored)) restored = cfg;  // 恢复值损坏 ⇒ 保留当前
            cfg = restored;
            const std::wstring wanted =
                cfg.hotkey.empty() ? std::wstring(config::DefaultHotkeyText()) : cfg.hotkey;
            if (wanted != hotkey_text) {
              std::wstring hotkey_error;
              const app::HotkeyStatus st = host.ApplyHotkey(wanted, &hotkey_error);
              if (st != app::HotkeyStatus::kOk) {
                cfg.hotkey = hotkey_text;  // 热键被占用 ⇒ 保留旧热键，磁盘配置也改回旧值
                host.NotifyHotkeyConflict(wanted);
              } else {
                hotkey_text = wanted;
                manager.SetHotkeyText(wanted);
              }
            }
            i18n::Language chosen = i18n::SystemPreferredLanguage();
            if (!cfg.language.empty() && cfg.language != L"auto") {
              bool ok = false;
              const i18n::Language parsed = i18n::ParseLanguageTag(cfg.language, &ok);
              if (ok) chosen = parsed;
            }
            i18n::SetLanguage(chosen);
            manager.ReloadTexts();
            ApplyAutostart(cfg.autostart);
            manager.SetInjectMode(cfg.inject_mode);
            manager.SetSendInputDelay(cfg.sendinput_delay_ms);
            logging::Level parsed = logging::Level::kError;
            if (logging::ParseLevel(config::LogLevelName(cfg.log_level), &parsed)) {
              logger.SetMinLevel(parsed);
            }
            config::SaveConfig(cfg_path, cfg);
            if (ctx != nullptr) {
              ctx->refreshed_changed = true;
              ctx->refreshed = cfg;
            }
          }
          MessageBoxW(owner, (std::wstring(Tr(L"短语库与设置已恢复")) + L"\n" + summary).c_str(),
                      Tr(L"迁移包导入完成"), MB_OK | MB_ICONINFORMATION);
          return;
        }
        default:
          return;
      }
    };
    if (!app::ShowSettingsDialog(manager.hwnd(), manager.dpi(), cfg, dir, test_hotkey,
                                 data_action, host.hotkey_active(), &res)) {
      // 关于页触发了更新：安装程序已启动，退出主进程让出程序文件。
      if (res.exit_for_update) PostQuitMessage(0);
      return;
    }
    cfg.inject_mode = res.inject_mode;
    cfg.log_level = res.log_level;
    cfg.autostart = res.autostart;
    // 语言：换语言后立刻重建可见文案（菜单与气泡在弹出时现查 Tr()，无需处理）。
    if (!res.language.empty()) {
      const bool changed = res.language != cfg.language;
      cfg.language = res.language;
      if (changed) {
        i18n::Language chosen = i18n::SystemPreferredLanguage();
        if (cfg.language != L"auto") {
          bool ok = false;
          const i18n::Language parsed = i18n::ParseLanguageTag(cfg.language, &ok);
          if (ok) chosen = parsed;
        }
        i18n::SetLanguage(chosen);
        manager.ReloadTexts();
      }
    }
    // 换全局热键：应用失败（被别人抢走）⇒ 保留原热键并弹窗 + 气泡提醒。
    const std::wstring new_hotkey = res.hotkey.empty() ? hotkey_text : res.hotkey;
    if (new_hotkey != hotkey_text) {
      std::wstring hotkey_error;
      const app::HotkeyStatus st = host.ApplyHotkey(new_hotkey, &hotkey_error);
      if (st != app::HotkeyStatus::kOk) {
        MessageBoxW(manager.hwnd(),
                     (Tr(L"无法应用新的全局热键 ") + new_hotkey + Tr(L"：\n") + hotkey_error +
                      Tr(L"\n\n原热键 ") + hotkey_text + Tr(L" 保持不变。"))
                         .c_str(),
                     Tr(L"快捷键未生效"), MB_OK | MB_ICONWARNING);
        host.NotifyHotkeyConflict(new_hotkey);
      } else {
        hotkey_text = new_hotkey;
        cfg.hotkey = new_hotkey;
        manager.SetHotkeyText(new_hotkey);
      }
    }
    if (!cfg_path.empty()) config::SaveConfig(cfg_path, cfg);
    ApplyAutostart(cfg.autostart);
    manager.SetInjectMode(cfg.inject_mode);
    manager.SetSendInputDelay(cfg.sendinput_delay_ms);
    logging::Level parsed = logging::Level::kError;
    if (logging::ParseLevel(config::LogLevelName(cfg.log_level), &parsed)) logger.SetMinLevel(parsed);
  };
  manager.SetOnOpenSettings(open_settings);
  host.SetOnOpenSettings(open_settings);
  host.SetOnToggleManager([&manager, &host, &logger]() {
    const ULONGLONG t0 = host.last_hotkey_tick();
    std::wstring e;
    manager.ToggleVisible(GetModuleHandleW(nullptr), &e);
    // M5 计时日志（plan §8「热键 → 面板可见」）：默认日志级别 error 不落盘，
    // 探针把 log_level 调成 info 才看得到。
    if (t0 != 0) {
      logger.Write(logging::Level::kInfo,
                  Tr(L"[perf] hotkey_to_panel_ms=") + std::to_wstring(GetTickCount64() - t0));
    }
  });
  if (!host.Start(&err)) {
    logger.Write(logging::Level::kError, Tr(L"托盘宿主启动失败: ") + err);
    return 3;
  }
  // 全局热键：默认 Alt+.（设置卡里可改）。被别的程序占用 ⇒ 气泡提醒 + 日志。
  {
    std::wstring hotkey_error;
    const app::HotkeyStatus st = host.ApplyHotkey(hotkey_text, &hotkey_error);
    if (st != app::HotkeyStatus::kOk) {
      logger.Write(level, Tr(L"全局热键未生效（") + hotkey_text + Tr(L"）：") + hotkey_error);
      host.NotifyHotkeyConflict(hotkey_text);
    }
  }
  manager.SetHotkeyText(hotkey_text);
  logger.Write(level, Tr(L"托盘图标已注册"));

  // 探针可见性：给了 --data-dir 且未要求导入/导出时，启动即显示管理器窗口。
  // Task 7 的 headless 分支（--import/--export）必须优先于此。
  // FLUXPHRASE_AUTO_SHOW=0 可关闭自动显示：探针要测「托盘常驻」口径（面板尚未创建），
  // 未设置该环境变量时行为与之前完全一致。
  bool auto_show = true;
  {
    wchar_t show_buf[16] = {};
    const DWORD show_n = ::GetEnvironmentVariableW(L"FLUXPHRASE_AUTO_SHOW", show_buf, 16);
    if (show_n > 0 && show_buf[0] == L'0') auto_show = false;
  }
  if (auto_show && !opts.data_dir.empty() && opts.import_path.empty() && opts.export_path.empty()) {
    std::wstring window_error;
    if (!manager.Show(GetModuleHandleW(nullptr), &window_error)) {
      logger.Write(logging::Level::kError, Tr(L"管理器窗口创建失败: ") + window_error);
    }
  }

  // M5 后台静默内存（用户 2026-12-22 要求 ≤10 MB）：纯托盘启动（面板未创建）时收缩一次工作集。
  if (manager.hwnd() == nullptr) {
    SetProcessWorkingSetSize(GetCurrentProcess(), static_cast<SIZE_T>(-1), static_cast<SIZE_T>(-1));
  }

  const int rc = host.Run();
  logger.Write(level, Tr(L"FluxPhrase 退出"));
  fluxphrase::app::RestorePendingClipboard();  // 提权窗口手动粘贴暂存的原剪贴板，在此还原
  return rc;
}
