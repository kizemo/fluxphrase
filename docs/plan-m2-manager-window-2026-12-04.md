# FluxPhrase M2（管理窗口）实施计划

- 计划日期：2026-12-04
- 分支：`m1-tray-config`（延续，不新建分支、不合并、不 push；M1 尚未合并，避免分叉）
- 基线提交：`119624fe795a262f07eff4b17ae27bfd9a8c0921`（M1 收口：53 tests / 0 failed / EXITCODE=0）
- 规格来源：`docs\fluxphrase-development-plan-v2.md`（M2 节 `:234-236`；§4.3 `:153-182`；P0 `:190-212`）
- 基座来源：`docs\extraction-boundary-audit.md:41`（FluxingPhrasesDialog 改造范围）
- 存储约束：`docs\storage-design-decision.md:14`（有损往返明示 + 导出前备份选项）
- 台账目录：`.superpowers\sdd\plan-m2-manager-window-2026-12-04\progress.md`（gitignored，本计划 Task 0 创建）

## 1. Goal

把 M1 的「托盘常驻 + 单实例 + 配置 + 日志」扩展成可用的短语编辑器：双击托盘或二次启动唤起一个
Win32 管理窗口，左分类树 / 右短语列表，支持分类与短语的增删改、同类内排序、搜索，以及带损失提示与
备份选项的 Fluxing 导入导出；所有变更立即原子落盘，重启不丢。

M2 完成即达成 `docs\fluxphrase-development-plan-v2.md:234-236` 的四项验收：

1. 增删改分类/短语重启不丢；
2. 拖拽排序持久化；
3. 导入导出走通真实样本；
4. 空库首启有引导文案。

**不在 M2 范围**（防止范围蔓延）：M3 热键与面板、M4 上屏注入、M5 设置界面、M6 迁移向导、
虚拟列表（5k 短语以内用普通 ListView）、多语言、撤销/重做栈、OLE 拖放、打包发布、打 tag。

## 2. Architecture

```
                 ┌──────────────────────────────────────────────┐
                 │ app\src\main.cpp                             │
                 │  解析 CLI → 单实例 guard → 路径 → 载库        │
                 │  → 日志 → TrayHost + 消息循环                 │
                 │  二次启动：PostOpenManagerToExisting()        │
                 └───────┬───────────────────────────┬──────────┘
                         │                           │
             ┌───────────▼──────────┐    ┌───────────▼─────────────┐
             │ app\src\ManagerWindow │    │ fluxtray\Tray + TrayHost│
             │  TreeView/ListView    │    │  kHostWindowClass       │
             │  Edit(搜索)/Status    │    │  kOpenManagerMessage    │
             │  PhraseDialog 等      │    │  托盘菜单「管理编辑器」  │
             └───────────┬──────────┘    └─────────────────────────┘
                         │
             ┌───────────▼───────────────────────────────────────┐
             │ fluxmanager（纯逻辑静态库，不依赖 user32/comctl32）│
             │  Session   单一写入口 + 快照回滚 + 写穿            │
             │  AtomicFile 临时文件 + MoveFileExW + 备份          │
             │  ImportExport 预演 / 损失统计 / 目标备份           │
             │  DialogLogic 校验 / 排序位移  Layout 纯布局函数     │
             │  Cli 参数解析   Paths 路径推导   Version 版本串    │
             └───────────┬───────────────────────────────────────┘
                         │
             ┌───────────▼──────────┐
             │ phrasecore\*.h       │  Library/Model/Search/
             │  Model/Search/Codec  │  Converter/FluxingCodec
             └──────────────────────┘
```

数据流：UI 只调用 `fluxmanager::Session`；Session 在库副本上执行操作 → 失败回滚 → 成功则
`SaveLibraryAtomic(path, lib)` 写穿 → 重算 `visible()`。UI 不直接调用 `SaveLibrary`，也不持有
可写库引用（只读 `session.library()`，列表项存 id 而非指针）。

## 3. Tech Stack

| 项 | 选择 | 理由 |
|---|---|---|
| 语言/工具链 | C++17 + MSVC v143（14.44.35207），`/W4` 无 `/WX` | 与 M0/M1 一致 |
| UI | Win32 原生控件 + comctl32 v6（TreeView/ListView/Edit/Button/STATIC/STATUSCLASSNAME）+ `TaskDialogIndirect` | M1 未引入任何 UI 框架；M2 不新增第三方 |
| 对话框 | 自建内存窗口 + 模态消息循环（`IsDialogMessage`），不用 `DialogBox` + .rc | 免引入资源编译，校验逻辑可抽纯函数单测 |
| 文件对话框 | `GetOpenFileNameW` / `GetSaveFileNameW`（comdlg32） | 免 COM 初始化；`IFileDialog` 的收益不值 M2 的复杂度 |
| 落盘 | `MoveFileExW(MOVEFILE_REPLACE_EXISTING \| MOVEFILE_WRITE_THROUGH)` | 断电/崩溃下旧文件不被截断 |
| 测试 | 现有 `test\harness.h`（`TEST_CASE` / `CHECK`）+ 新增 `testutil` 临时目录助手 | 与 53 个既有用例同构 |
| 打包 | 无 | M1/M2 不打包不发布 |

## 4. Spec（M2 原文与拆解）

`docs\fluxphrase-development-plan-v2.md:234-236` 原文：

> ### M2：管理窗口（2~3 天）
> 以 FluxingPhrasesDialog 为基座：分类树（左）+ 短语列表（右）、CRUD 对话框、拖拽排序、导入导出 UI（含损失提示与备份选项）。
> **验收**：增删改分类/短语重启不丢；拖拽排序持久化；导入导出走通真实样本；空库首启有引导文案。

拆解为可验证条目：

| 规格词 | M2 落地 | 证据形态 |
|---|---|---|
| 分类树（左） | TreeView：根「全部短语」+「默认分类」+ 层级分类；选中过滤列表 | 探针读 `TVM_GETCOUNT` + 列表计数 |
| 短语列表（右） | ListView（报表模式，两列「短语」「编码」），支持多选 | 探针读 `LVM_GETITEMCOUNT` + 截图 |
| CRUD 对话框 | 短语对话框（内容/编码/分类）+ 分类对话框（名称/父级） | 单元测校验逻辑 + 探针开窗/取消 |
| 拖拽排序 | 列表内同类重排、树内同父重排；`LVM_SETINSERTMARK`/`TVM_SETINSERTMARK` 插入线 | 手工鼠标验证 + 命令式排序持久化脚本 |
| 导入导出 UI | 文件对话框 + 预演计数确认 + 损失提示 + 「导出前备份目标文件」勾选 | 单元测预演/备份 + 验收脚本走文件 |
| 损失提示 | 导入：重复/空条目计数；导出：丢弃 code/层级/排序/时间戳计数 | 预览数据结构 + 对话框文本契约 |
| 空库引导 | 列表区居中 STATIC：「还没有短语。点击『新建短语』开始，或从 Fluxing 导入。」 | 探针 `WM_GETTEXT` 精确匹配 |

`docs\extraction-boundary-audit.md:41` 的三条硬约束写进设计：

- 剥离子进程 + 命名 pipe，改进程内调用（`PhrasesDialogIPC.cpp:289-332`、`PipeClient.cpp` 不再参与）；
- 保留交互骨架：顶部输入 + Add、列表、底部按钮、选中 → 回填输入 → Edit；
- 搜索框是**新增能力**（旧对话框 `PhrasesDialog.cpp:10` 无搜索）；DPI 参照 `PhrasesDialog.h:152-156`。

## 5. M1 基线（已交付、可回读）

| 事实 | 值 / 路径 |
|---|---|
| HEAD | `119624fe795a262f07eff4b17ae27bfd9a8c0921`（parent `000feb68`） |
| 分支 | `m1-tray-config`，remote 计数 0 |
| 门禁 | `== 53 tests, 0 failed ==`，EXITCODE=0，`APP ... exists=True` |
| 工程 | 7 个：phrase-core(0001) / tests(0002) / yaml-cpp(0003) / config(0004) / logging(0005) / tray(0006) / app(0007) |
| app 源 | `src\app\src\main.cpp`、`TrayHost.h`、`TrayHost.cpp`；vcxproj 通配 `src\*.cpp` / `src\*.h` |
| 测试源 | `test\*.cpp` 通配进 `phrase-core-tests.vcxproj`；`testutil.h` 仅有 `FixturePath/FileExists/ReadFileBytes/WriteFileBytes` |
| phrase-core | `Library{Add/Update/Delete/Move Phrase, Add/Rename/Delete Category, AllocId, Find*}`；**无任何重排 API** |
| 排序语义 | `AddPhrase` sort=同分类 max+1；`MovePhrase` 换类后 sort=新分类 max+1，旧分类留空洞 |
| 落盘 | `SaveLibrary` 先序列化到 `ostringstream` 再截断写（非原子） |
| 导入导出 | `Converter.h`：`ImportFluxing` + `ImportReport{imported, skipped_duplicate, skipped_empty, categories_created}`；`ExportFluxing` 注释明示有损 |
| 编码 | `FluxingCodec.h`：`LoadFluxingYaml(path, out)` / `SaveFluxingYaml(path, phrases)` |
| 启动顺序 | `--help` → guard → config 载入/备份/写默认 → Logger → `TrayHost.Start/Run` |
| 二次启动 | guard 失败即写 error 日志并 `return 0`（静默退出，M1-D1） |
| manifest | **无**（vcxproj 无 `<Manifest>`、无 `<AdditionalManifestFiles>`、无 comctl32/comdlg32 依赖） |
| M1 遗留 | 3 Minor + 4 Info 留 M1 合并前终审；M2 只记录不处理 |

## 6. Global Constraints（继承 + 新增）

继承 M1（逐条仍然有效）：

1. `phrase-core` 是纯库：不得 include `windows.h`、不得依赖 IPC。
2. `thirdparty\yaml-cpp\**` 92 个 vendored 文件字节不动；thirdparty 跟踪数 93。
3. 判据必须有鉴别力：好/坏样本各跑一次；变异证明强制（green → mutant-red → restore-green）；
   0 命中不等于生效；一切自报数字必须独立复跑取证。
4. 真实用户数据只读：仅 `%APPDATA%\FluxPhrase\config.yaml` 与 `%LOCALAPPDATA%\FluxPhrase\logs\`；
   **绝不读写真实 `%APPDATA%\Fluxing\phrases.yaml`**（ABSENT，M0 W1 未闭合）。
5. 不打包、不发布、不打 tag、不 push、禁 force-push、不 amend。
6. 变异还原用逐字逆向 `edit` 或 `WriteAllBytes(原始快照)`；禁 `git checkout`、禁 `Copy-Item`
   （保留旧 mtime ⇒ MSBuild 跳过编译 ⇒ 假红/假绿）。还原证明 = SHA256 == 基准 + `git hash-object`
   == HEAD blob + `git diff HEAD` 空。
7. 变异/重建一律走 `flux-phrase.sln`（直接编 vcxproj 时 `$(SolutionDir)` 未定义 ⇒ C1083）。
8. MSVC 无 `/utf-8` ⇒ 窄中文字面量按 ACP936；日志 UTF-8 无 BOM；PowerShell 管道中文 ACP936 污染
   ⇒ 脚本只输出 ASCII 标记 `[PASS]/[FAIL]/[SKIP]`。
9. 互斥名 `Local\FluxPhrase.SingleInstance.v1` 与 app 共用 ⇒ 跑门禁/验收前 `fluxphrase.exe` 进程数必须为 0。
10. 临时产物只进 gitignored 目录（`build\`、`.superpowers\sdd\`）；SDD 目录整体 gitignored。
11. 用户未跟踪草稿 `FluxPhrase-Development-Plan.md` 存在于工作树，**勿 add**。

M2 新增：

12. `fluxmanager` 只依赖 phrase-core + kernel32；不得链接 user32/comctl32/shell32（UI 全在 app）。
13. 所有自动化运行必须带 `--data-dir <仓库内或 %TEMP% 的临时目录>`；测试不得触达真实
    `%APPDATA%\FluxPhrase`。
14. UI 字符串一律宽字符（`L"..."`），不得进窄字面量；写盘内容一律 `WriteLibraryYaml` 的 UTF-8 路径。
15. 资源字节：`docs\**\*.md` = no BOM + LF + 尾 LF；C++ 源/头 = BOM + LF + 尾 LF；
    `.vcxproj`/`.sln`/`.manifest` = no BOM + LF + 无尾换行；`tools\*.ps1` = BOM + LF + 无尾换行。
16. 一次性 UI 变更只允许在 app 层出现；`fluxmanager` 的每个公开函数必须可在无窗口环境单测。

## 7. 相对 M1 的工程修订（R1–R3）

- **R1 构建图**：新增第 8 个工程 `flux-manager`（静态库，GUID `{6A1B2C3D-0008-4A0A-9E08-000000000008}`）；
  `fluxphrase-app` 加 `<Manifest Include="FluxPhrase.manifest" />`、Include 目录 `src\manager\include`、
  链接 `comctl32;comdlg32`、`_WIN32_WINNT=0x0600`（若已定义则不重复）；`phrase-core-tests` 加
  ProjectReference 到 flux-manager。`tools\build-and-test.ps1` 不改（走 sln）。
- **R2 启动顺序**：`--help` → `ParseCommandLine` → guard → 路径解析（`--data-dir`）→ 载库 → 日志
  → 若 `--import/--export` 则 headless 执行并退出 → 否则 `TrayHost` + 消息循环。headless 同样取 guard
  （已有实例 ⇒ 退出码 4），避免与运行中的 UI 争写同一 `phrases.yaml`。
- **R3 路径**：`--data-dir D` 时 `config.yaml` 与 `phrases.yaml` 都在 `D`；日志仍在
  `%LOCALAPPDATA%\FluxPhrase\logs\`（M1-D4 不变）。不修改 `fluxconfig` 库的 `DefaultConfigPath`。

## 8. 设计决定（M2-D1 – M2-D18）

- **M2-D1 分支**：在 `m1-tray-config` 上继续，提交链紧接 `119624f`；M1 合并策略另议。
- **M2-D2 库分层**：`fluxmanager` 纯逻辑（Cli/Paths/Version/Session/ImportExport/DialogLogic/Layout），
  仅 `AtomicFile` 使用 Win32 文件 API；UI 全在 `src\app\src\`。
- **M2-D3 单一写入口**：所有数据变更经 `Session`；Session 内 `Mutate()` 先快照、失败回滚、成功写穿。
  不存在第二条写 `phrases.yaml` 的代码路径（headless 导入导出也经 Session）。
- **M2-D4 原子写**：`WriteFileAtomic` = 同目录 `path + L".tmp-" + pid (+序号)` + `FlushFileBuffers` +
  `MoveFileExW(REPLACE_EXISTING|WRITE_THROUGH)`；任一步失败删临时文件、旧文件字节不动。
- **M2-D5 备份**：`BackupFile(path)` 生成 `path + L".bak-" + yyyyMMdd-HHmmss`（同名则追加 `-1/-2`），
  返回备份全路径；导出目标已存在时默认勾选备份。
- **M2-D6 导入语义**：追加合并，不删除现有数据；重复判定沿用 `ImportFluxing`；先预演（库副本），
  确认后一次 `ReplaceLibrary` 落盘；现有 `phrases.yaml` 非空时默认先备份。
- **M2-D7 导出语义**：`ExportFluxing` → 写 `target + L".tmp-export"` → `MoveFileExW` 替换；
  目标存在时用 `TaskDialogIndirect` 确认并带 verification checkbox（默认勾选「导出前备份目标文件」）。
- **M2-D8 二次启动**：`fluxtray` 暴露 `kHostWindowClass`、`kOpenManagerMessage = WM_APP + 2`、
  `PostOpenManagerToExisting(timeout_ms)`；`TrayHost::SetOnOpenManager(callback)`；main 在 guard 失败时
  调用，成功即 `return 0`，失败回退 M1 静默退出（error 日志）。
- **M2-D9 关闭语义**：`WM_CLOSE` = `ShowWindow(SW_HIDE)`，不销毁；退出仅经「文件 → 退出」或托盘菜单退出，
  退出前先隐藏窗口再 `DestroyWindow`，然后 `PostQuitMessage`。
- **M2-D10 CLI 契约**：`--data-dir <dir>`（三种模式共用）、`--import <file>`、`--export <file>`；
  退出码 `0` 成功 / `2` 参数错误 / `3` 数据或 IO 错误 / `4` 已有实例。headless 标准输出**只打 ASCII**。
- **M2-D11 重排 API**：`Library::ReorderPhrases(category_id, ids)` 与
  `Library::ReorderCategories(parent_id, ids)`；ids 必须与 scope 内集合完全相等（无重复/缺失/越界），
  否则返回 false 且库不变；成功按序重写 `sort = 1..n`。不改 `MovePhrase` 语义，UI 跨分类移动后压实目标分类。
- **M2-D12 拖拽**：进程内鼠标拖拽（`LVN_BEGINDRAG`/`TVN_BEGINDRAG` + `SetCapture` + 插入线），
  **不用 OLE 数据对象**；仅同类（同分类）/同父级重排，跨分类/换父走编辑对话框；搜索态禁用拖拽与移动命令。
- **M2-D13 搜索**：`SearchPhrases(lib, query, -1)`；空 query 时按选中分类过滤；搜索时列表只读（禁止排序/拖拽）。
- **M2-D14 DPI**：manifest 声明 `PerMonitorV2` + `supportedOS Win10`；字体取
  `SystemParametersInfoW(SPI_GETNONCLIENTMETRICS)`；`WM_DPICHANGED` 重设字体并 `ComputeLayout` 重排。
- **M2-D15 空库引导**：列表区中央 STATIC（ID `IDC_EMPTY`），文案固定
  「还没有短语。点击『新建短语』开始，或从 Fluxing 导入。」；列表非空时 `ShowWindow(SW_HIDE)`。
- **M2-D16 命令 ID 契约**：菜单/命令 ID 固定并写入本计划（见 §9.3），验收脚本按号发送 `WM_COMMAND`；
  改号视为破坏性变更，需计划修订。
- **M2-D17 版本串**：`fluxmanager\Version.h` 提供 `kVersion = L"0.2.0"` 与 `FormatVersion()`；
  「关于」与验收共用同一来源。不复用 `phrasecore\Version.h`（那是库锚点 `PhraseCoreVersion()`）。
- **M2-D18 错误呈现**：状态栏显示最近一次错误（截断 120 字符），同时写 `logging` error 级；
  不吞错、不弹重复框（写盘失败仅一次 TaskDialog）。

## 9. File Structure 与工程清单

### 9.1 工程表（8 个）

| # | 工程 | GUID | 类型 | 输出 | 依赖 |
|---|---|---|---|---|---|
| 0001 | `src\phrase-core\phrase-core.vcxproj` | `{6A1B2C3D-0001-4A0A-9E01-000000000001}` | 静态库 | `phrase-core.lib` | yaml-cpp |
| 0002 | `test\phrase-core-tests.vcxproj` | `{6A1B2C3D-0002-4A0A-9E02-000000000002}` | 控制台 | `phrase-core-tests.exe` | 0001/0004/0005/0006/**0008** |
| 0003 | `thirdparty\yaml-cpp.vcxproj` | `{6A1B2C3D-0003-4A0A-9E03-000000000003}` | 静态库 | `yaml-cpp.lib` | — |
| 0004 | `src\config\config.vcxproj` | `{6A1B2C3D-0004-4A0A-9E04-000000000004}` | 静态库 | `flux-config.lib` | — |
| 0005 | `src\logging\logging.vcxproj` | `{6A1B2C3D-0005-4A0A-9E05-000000000005}` | 静态库 | `flux-logging.lib` | — |
| 0006 | `src\tray\tray.vcxproj` | `{6A1B2C3D-0006-4A0A-9E06-000000000006}` | 静态库 | `flux-tray.lib` | — |
| 0007 | `src\app\fluxphrase-app.vcxproj` | `{6A1B2C3D-0007-4A0A-9E07-000000000007}` | Windows | `FluxPhrase.exe` | 0001/0004/0005/0006/**0008** |
| **0008** | **`src\manager\flux-manager.vcxproj`** | **`{6A1B2C3D-0008-4A0A-9E08-000000000008}`** | 静态库 | `flux-manager.lib` | 0001 |

依赖无环：phrase-core → flux-manager → app；config/logging/tray 只被 app 依赖。

### 9.2 新增与修改文件

新增（C++ = BOM + LF + 尾 LF）：

```
src\manager\flux-manager.vcxproj                 （no BOM + LF + 无尾换行）
src\manager\include\fluxmanager\Cli.h
src\manager\include\fluxmanager\Paths.h
src\manager\include\fluxmanager\Version.h
src\manager\include\fluxmanager\AtomicFile.h
src\manager\include\fluxmanager\Session.h
src\manager\include\fluxmanager\ImportExport.h
src\manager\include\fluxmanager\DialogLogic.h
src\manager\include\fluxmanager\Layout.h
src\manager\src\Cli.cpp  Paths.cpp  Version.cpp  AtomicFile.cpp
src\manager\src\Session.cpp  ImportExport.cpp  DialogLogic.cpp  Layout.cpp
src\app\FluxPhrase.manifest                       （no BOM + LF + 无尾换行）
src\app\src\ManagerWindow.h / .cpp                （窗口骨架、菜单、命令路由、状态栏）
src\app\src\PhraseDialog.h / .cpp                 （短语增改对话框）
src\app\src\CategoryDialog.h / .cpp               （分类增改对话框）
src\app\src\DragSort.h / .cpp                      （列表/树插入线拖拽）
src\app\src\ImportExportUi.h / .cpp               （文件对话框 + 预演/损失/备份确认）
src\app\src\Headless.h / .cpp                     （--import/--export 执行与 ASCII 输出）
src\app\src\UiSupport.h / .cpp                    （字体、DPI、TaskDialog 包装、状态栏）
test\test_cli.cpp  test_paths_atomic.cpp  test_session.cpp
test\test_import_export.cpp  test_dialog_logic.cpp  test_layout.cpp
tools\m2-window-probe.ps1                          （BOM + LF + 无尾换行）
tools\m2-acceptance.ps1                            （BOM + LF + 无尾换行）
docs\m2-acceptance-report-2026-12-04.md            （no BOM + LF + 尾 LF）
docs\handoff-m2-2026-12-04.md                      （no BOM + LF + 尾 LF，Task 10）
```

修改：

- `src\phrase-core\include\phrasecore\Model.h`：`Library` 增加两个重排方法声明。
- `src\phrase-core\src\Model.cpp`：实现重排（新增分节，不动既有函数）。
- `src\app\fluxphrase-app.vcxproj`：manifest 项、Include 目录、链接库、`_WIN32_WINNT`。
- `src\app\src\main.cpp`：CLI 解析、`--data-dir`、headless 分支、guard 失败唤起、管理器接线。
- `src\tray\include\fluxtray\Tray.h` + `src\tray\src\Tray.cpp`（或 TrayHost 所在 TU）：宿主类名常量、
  `kOpenManagerMessage`、`PostOpenManagerToExisting`、`SetOnOpenManager`。
- `src\app\src\TrayHost.h/.cpp`：`SetOnOpenManager` 与消息分发。
- `test\testutil.h`：`MakeTempDir` / `RemoveTree`（仅测试用，`std::filesystem`）。
- `test\phrase-core-tests.vcxproj`：ProjectReference 到 flux-manager。
- `flux-phrase.sln`：加入 0008（含 Debug/Release 两套配置映射）。
- `tools\build-and-test.ps1`：不改。

### 9.3 命令 ID 契约（M2-D16）

| ID | 命令 | 快捷键 |
|---|---|---|
| 1001 | 文件 → 导入… | Ctrl+I |
| 1002 | 文件 → 导出… | Ctrl+E |
| 1003 | 文件 → 退出 | — |
| 1101 | 编辑 → 新建短语… | Ctrl+N |
| 1102 | 编辑 → 编辑短语… | F2 |
| 1103 | 编辑 → 删除短语… | Del |
| 1104 | 编辑 → 上移 | Alt+Up |
| 1105 | 编辑 → 下移 | Alt+Down |
| 1201 | 分类 → 新建分类… | Ctrl+Shift+N |
| 1202 | 分类 → 重命名分类… | F4 |
| 1203 | 分类 → 删除分类… | — |
| 1301 | 帮助 → 关于 | — |

子控件 ID：`IDC_SEARCH 2001`、`IDC_TREE 2002`、`IDC_LIST 2003`、`IDC_EMPTY 2004`、`IDC_STATUS 2005`。
窗口类名：管理器 `FluxPhraseManagerWindow`；短语对话框 `FluxPhrasePhraseDialog`；分类对话框
`FluxPhraseCategoryDialog`。

## 10. Task 0 – Task 10

> 每个 Task 由 worker 实现、verifier 独立复跑；控制器不改产品代码。测试数从 53 起只增不减，
> 预计收口 ~120（±5），以门禁实际计数为准。任务节内代码为计划期草案，字段/宏以现有
> `Model.h`、`harness.h`、`testutil.h` 为准。

### Task 0：构建图 + manifest + CLI/Paths/Version 纯逻辑

**Files**：`src\manager\flux-manager.vcxproj`、`Cli.h/.cpp`、`Paths.h/.cpp`、`Version.h/.cpp`、
`src\app\FluxPhrase.manifest`、`flux-phrase.sln`、`src\app\fluxphrase-app.vcxproj`、
`test\phrase-core-tests.vcxproj`、`test\test_cli.cpp`、`test\test_paths_atomic.cpp`（Paths 部分）。

**Interfaces**
- Consumes：无（新库只依赖 phrase-core 头）。
- Produces：`fluxmanager::ParseCommandLine`、`fluxmanager::JoinPath`、`fluxmanager::PhrasesPathFor`、
  `fluxmanager::kVersion` / `FormatVersion()`。

**Step 1 写失败测试**（`test\test_cli.cpp`，真实代码）

```cpp
#include "harness.h"
#include <string>
#include <vector>
#include "fluxmanager/Cli.h"

TEST_CASE(cli_data_dir_is_parsed) {
  std::vector<std::wstring> args{L"--data-dir", L"C:\\tmp\\fp"};
  fluxmanager::Options o;
  std::wstring err;
  CHECK(fluxmanager::ParseCommandLine(args, &o, &err) == fluxmanager::ParseResult::Ok);
  CHECK(o.data_dir == L"C:\\tmp\\fp");
  CHECK(o.import_path.empty() && o.export_path.empty());
}

TEST_CASE(cli_missing_value_is_error) {
  std::vector<std::wstring> args{L"--data-dir"};
  fluxmanager::Options o;
  std::wstring err;
  CHECK(fluxmanager::ParseCommandLine(args, &o, &err) == fluxmanager::ParseResult::Error);
  CHECK(!err.empty());
}

TEST_CASE(cli_unknown_flag_is_error) {
  std::vector<std::wstring> args{L"--nope"};
  fluxmanager::Options o;
  std::wstring err;
  CHECK(fluxmanager::ParseCommandLine(args, &o, &err) == fluxmanager::ParseResult::Error);
}

TEST_CASE(cli_import_and_export_are_exclusive) {
  std::vector<std::wstring> args{L"--import", L"a.yaml", L"--export", L"b.yaml"};
  fluxmanager::Options o;
  std::wstring err;
  CHECK(fluxmanager::ParseCommandLine(args, &o, &err) == fluxmanager::ParseResult::Error);
}

TEST_CASE(cli_help_wins_over_other_args) {
  std::vector<std::wstring> args{L"--data-dir", L"C:\\tmp\\fp", L"--help"};
  fluxmanager::Options o;
  std::wstring err;
  CHECK(fluxmanager::ParseCommandLine(args, &o, &err) == fluxmanager::ParseResult::Help);
}

TEST_CASE(cli_duplicate_flag_is_error) {
  std::vector<std::wstring> args{L"--data-dir", L"a", L"--data-dir", L"b"};
  fluxmanager::Options o;
  std::wstring err;
  CHECK(fluxmanager::ParseCommandLine(args, &o, &err) == fluxmanager::ParseResult::Error);
}
```

`test_paths_atomic.cpp` 的 Paths 部分（AtomicFile 用例在 Task 2 补齐）：

```cpp
TEST_CASE(paths_phrases_beside_config) {
  CHECK(fluxmanager::PhrasesPathFor(L"C:\\a\\b\\config.yaml") == L"C:\\a\\b\\phrases.yaml");
  CHECK(fluxmanager::PhrasesPathFor(L"D:/data/config.yaml") == L"D:/data/phrases.yaml");
  CHECK(fluxmanager::PhrasesPathFor(L"config.yaml") == L"phrases.yaml");
  CHECK(fluxmanager::JoinPath(L"C:\\a", L"config.yaml") == L"C:\\a\\config.yaml");
  CHECK(fluxmanager::JoinPath(L"C:\\a\\", L"config.yaml") == L"C:\\a\\config.yaml");
}
```

**Step 2 确认红**：`build-and-test.ps1` 报 C1083（找不到 `fluxmanager/Cli.h`），
日志 `build\m2-task0-gate.log`；确认红不是语法/工程配置以外的原因。

**Step 3 实现**

1. 复制 `src\config\config.vcxproj` 的公共属性块建 `flux-manager.vcxproj`：GUID 0008、
   `TargetName=flux-manager`、`<ClCompile Include="src\*.cpp" />`、`<ClInclude Include="include\fluxmanager\*.h" />`、
   Include 目录 `include`、ProjectReference 到 phrase-core、`ConfigurationType=StaticLibrary`、
   `LanguageStandard=stdcpp17`。
2. `Cli.h`：`enum class ParseResult { Ok, Help, Error };` + `struct Options{bool help; std::wstring data_dir, import_path, export_path;}`；
   实现按 §M2-D10 的规则（重复/未知/缺值均为 Error，`--help` 优先）。
3. `Paths.h`：`JoinPath` 去重分隔符；`PhrasesPathFor` 取最后一个 `\\` 或 `/` 前缀，无分隔符返回 `L"phrases.yaml"`。
4. `Version.h`：`inline constexpr wchar_t kVersion[] = L"0.2.0";` + `std::wstring FormatVersion();`
5. `src\app\FluxPhrase.manifest`：assemblyIdentity + Common-Controls 6.0 依赖 + `dpiAware=true/pm` +
   `dpiAwareness=PerMonitorV2` + `supportedOS` Win10 GUID；app vcxproj 加 `<Manifest Include="FluxPhrase.manifest" />`、
   Include 目录 `src\manager\include`、链接 `comctl32;comdlg32`、`_WIN32_WINNT=0x0600`。
   app 源码此时**不**引用 comctl32，先只保证构建图与 manifest 嵌入成立。
6. `test\phrase-core-tests.vcxproj` 加 ProjectReference 到 flux-manager；sln 加 0008（Debug/Release）。

**Step 4 复跑绿 + 取证**

```powershell
pwsh -NoProfile -File tools\build-and-test.ps1 2>&1 | Tee-Object -FilePath build\m2-task0-gate.log | Select-Object -Last 10; "EXITCODE=$LASTEXITCODE"
```

期望 `== 59 tests, 0 failed ==`、EXITCODE=0；额外取证：`dumpbin /headers` 不必要，改为
`Select-String` exe 字节中 `Microsoft.Windows.Common-Controls` 命中 ≥1（UTF-8 资源），记入台账。

**Step 5 提交**：`feat(m2): manager build graph, manifest and CLI parsing`

---

### Task 1：phrase-core 重排 API（排序持久化地基）

**Files**：`src\phrase-core\include\phrasecore\Model.h`、`src\phrase-core\src\Model.cpp`、
`test\test_reorder.cpp`。

**Interfaces**
- Consumes：`Library::categories/phrases`、`AllocId` 既有语义。
- Produces：`bool Library::ReorderPhrases(int64_t category_id, const std::vector<int64_t>& ordered_ids)`、
  `bool Library::ReorderCategories(int64_t parent_id, const std::vector<int64_t>& ordered_ids)`。

**Step 1 写失败测试**（`test\test_reorder.cpp`，真实代码）

```cpp
#include "harness.h"
#include "testutil.h"
#include <sstream>
#include <vector>
#include "phrasecore/Model.h"

namespace {
phrasecore::Library MakeTwoCategories() {
  phrasecore::Library lib;
  lib.AddCategory(L"问候", 0);
  lib.AddCategory(L"工作", 0);
  lib.AddPhrase(L"你好", 1);
  lib.AddPhrase(L"早上好", 1);
  lib.AddPhrase(L"收到", 2);
  return lib;
}

std::string Serialize(const phrasecore::Library& lib) {
  std::ostringstream oss;
  phrasecore::WriteLibraryYaml(oss, lib);
  CHECK(phrasecore::CommitStream(oss));
  return oss.str();
}
}  // namespace

TEST_CASE(reorder_phrases_rewrites_one_based_sort) {
  auto lib = MakeTwoCategories();
  CHECK(lib.ReorderPhrases(1, {3, 1, 2}));  // 问候类当前顺序 1,2 ⇒ 换成 3,1,2
  CHECK(lib.FindPhrase(3)->sort == 1);
  CHECK(lib.FindPhrase(1)->sort == 2);
  CHECK(lib.FindPhrase(2)->sort == 3);
  CHECK(lib.FindPhrase(4)->sort == 1);  // 其他分类不受影响
}

TEST_CASE(reorder_phrases_rejects_non_permutation) {
  auto lib = MakeTwoCategories();
  const std::string before = Serialize(lib);
  CHECK(!lib.ReorderPhrases(1, {3, 1}));        // 缺失
  CHECK(!lib.ReorderPhrases(1, {3, 1, 2, 2}));  // 重复
  CHECK(!lib.ReorderPhrases(1, {3, 1, 99}));    // 越界
  CHECK(!lib.ReorderPhrases(1, {3, 1, 4}));     // 他分类成员
  CHECK(Serialize(lib) == before);              // 失败不改库
}

TEST_CASE(reorder_phrases_empty_scope) {
  auto lib = MakeTwoCategories();
  CHECK(lib.ReorderPhrases(77, {}));        // 空 scope + 空序列 = 合法 no-op
  CHECK(!lib.ReorderPhrases(77, {1}));      // 空 scope + 非空 = 拒绝
}

TEST_CASE(reorder_categories_rewrites_siblings) {
  auto lib = MakeTwoCategories();
  CHECK(lib.ReorderCategories(0, {2, 1}));
  CHECK(lib.FindCategory(2)->sort == 1);
  CHECK(lib.FindCategory(1)->sort == 2);
  CHECK(!lib.ReorderCategories(0, {2}));
}

TEST_CASE(reorder_persists_through_save_load) {
  auto lib = MakeTwoCategories();
  CHECK(lib.ReorderPhrases(1, {3, 1, 2}));
  std::wstring path = testutil::FixturePath(L"_tmp_reorder_lib.yaml");
  CHECK(phrasecore::SaveLibrary(path, lib));
  phrasecore::Library loaded;
  CHECK(phrasecore::LoadLibrary(path, loaded));
  CHECK(loaded.FindPhrase(3)->sort == 1);
  CHECK(loaded.FindPhrase(2)->sort == 3);
  DeleteFileW(path.c_str());
}
```

`FindPhrase` 返回指针可能为 `nullptr`；实现测试时按 `Model.h` 实际签名加断言，不吞空指针。

**Step 2 确认红**：C2039（`ReorderPhrases` 不是 `Library` 成员）。

**Step 3 实现**

1. scope 收集：`phrases` 中 `category_id == category_id` 的 id 集合（categories 用 `parent_id == parent_id`；
   注意 `parent_id == 0` 表示顶级，与 `category_id == 0` 表示默认分类同构）。
2. 校验：`ordered_ids.size() == scope.size()`；无重复；每个 id ∈ scope；任一不满足 `return false`（不写任何字段）。
3. 写入：`for i: FindPhrase(ordered_ids[i])->sort = static_cast<decltype(sort)>(i + 1);`
4. 只加新分节，**不动** `MovePhrase`（避免 M0/M1 语义回归）。

**Step 4 变异证明（强制，记录命令与输出）**

- 变异 A：`i + 1` → `i` ⇒ `reorder_phrases_rewrites_one_based_sort` 必须红。
- 变异 B：删掉「重复检查」一行 ⇒ `reorder_phrases_rejects_non_permutation` 必须红。
- 还原：逐字逆向 `edit`（或 `WriteAllBytes` 原始快照）→ 复跑绿 → 记录 SHA256 与 `git diff HEAD` 空。

**Step 5 复跑绿 + 提交**：期望 69 tests；`feat(m2): add reorder APIs to phrase-core library`

---

### Task 2：Paths 补齐 + AtomicFile + Session（核心单测）

**Files**：`AtomicFile.h/.cpp`、`Session.h/.cpp`、`test\testutil.h`（临时目录助手）、
`test\test_paths_atomic.cpp`、`test\test_session.cpp`。

**Interfaces**
- Consumes：`phrasecore::Library`、`SaveLibrary`/`LoadLibrary`、`SearchPhrases`。
- Produces：`WriteFileAtomic`、`SaveLibraryAtomic`、`BackupFile`、`TimestampSuffix`；
  `Session`（§9.2 契约）；`testutil::MakeTempDir/RemoveTree`。

**Step 1 写失败测试**（真实代码节选）

```cpp
TEST_CASE(atomic_write_replaces_bytes_and_leaves_no_temp) {
  const std::wstring dir = testutil::MakeTempDir(L"fp-atomic");
  const std::wstring path = fluxmanager::JoinPath(dir, L"config.yaml");
  CHECK(testutil::WriteFileBytes(path, "old-bytes"));
  std::wstring err;
  CHECK(fluxmanager::WriteFileAtomic(path, "new-bytes", &err));
  CHECK(testutil::ReadFileBytes(path) == "new-bytes");
  CHECK(testutil::CountFilesMatching(dir, L"*.tmp-*") == 0);
  testutil::RemoveTree(dir);
}

TEST_CASE(atomic_write_failure_keeps_old_bytes) {
  const std::wstring dir = testutil::MakeTempDir(L"fp-atomic-fail");
  const std::wstring path = fluxmanager::JoinPath(dir, L"config.yaml");
  CHECK(testutil::WriteFileBytes(path, "keep-me"));
  std::wstring err;
  // 目标被替换成同名目录 ⇒ MoveFileExW 必然失败
  const std::wstring blocked = fluxmanager::JoinPath(dir, L"blocked");
  CHECK(testutil::WriteFileBytes(blocked, "x"));
  CHECK(!fluxmanager::WriteFileAtomic(blocked, "y", &err));
  CHECK(testutil::ReadFileBytes(blocked) == "x");
  CHECK(!err.empty());
  CHECK(testutil::CountFilesMatching(dir, L"*.tmp-*") == 0);
  testutil::RemoveTree(dir);
}

TEST_CASE(session_add_phrase_persists_immediately) {
  const std::wstring dir = testutil::MakeTempDir(L"fp-session");
  const std::wstring path = fluxmanager::JoinPath(dir, L"phrases.yaml");
  phrasecore::Library empty;
  fluxmanager::Session s(empty, path);
  CHECK(s.AddPhrase(L"你好", L"nihao", 0));
  phrasecore::Library loaded;
  CHECK(phrasecore::LoadLibrary(path, loaded));
  CHECK(loaded.phrases.size() == 1);
  CHECK(loaded.phrases[0].content == L"你好");
  CHECK(loaded.phrases[0].code == L"nihao");
  testutil::RemoveTree(dir);
}

TEST_CASE(session_save_failure_rolls_back_memory) {
  const std::wstring dir = testutil::MakeTempDir(L"fp-session-fail");
  const std::wstring path = fluxmanager::JoinPath(dir, L"phrases.yaml");
  phrasecore::Library empty;
  fluxmanager::Session s(empty, path);
  s.SetSaveFn([](const phrasecore::Library&, std::wstring* err) {
    *err = L"disk full";
    return false;
  });
  CHECK(!s.AddPhrase(L"x", L"", 0));
  CHECK(s.library().phrases.empty());
  CHECK(s.visible().empty());
  CHECK(s.last_error() == L"disk full");
  testutil::RemoveTree(dir);
}

TEST_CASE(session_search_overrides_category_filter) {
  phrasecore::Library lib;
  lib.AddCategory(L"问候", 0);
  lib.AddPhrase(L"你好", 1);
  lib.AddPhrase(L"收到", 0);
  fluxmanager::Session s(lib, L"unused.yaml");
  s.SetSelectedCategory(1);
  CHECK(s.visible().size() == 1);
  s.SetSearch(L"收");
  CHECK(s.visible().size() == 1);
  CHECK(s.visible()[0]->content == L"收到");
  s.SetSearch(L"");
  CHECK(s.visible().size() == 1);
}
```

**Step 2 确认红**：C1083（`fluxmanager/AtomicFile.h`）。

**Step 3 实现**

1. `WriteFileAtomic`：`CreateFileW(CREATE_NEW)` 最多尝试 10 个序号；写满后 `FlushFileBuffers`；
   `CloseHandle` 后 `MoveFileExW`；失败路径 `DeleteFileW` 清理并写 `error`（含 `GetLastError()`）。
2. `SaveLibraryAtomic`：`ostringstream` + `WriteLibraryYaml` + `CommitStream` → `WriteFileAtomic`。
3. `BackupFile`：`CopyFileW(path, backup, FALSE)`；后缀冲突追加 `-1/-2`。
4. `Session::Mutate`：`Library snapshot = library_` → `op(library_)` 失败则 `library_ = snapshot`；
   成功则 `save_fn_(library_, &err)`，失败同样回滚；成功 `RecomputeVisible()`。
5. `RecomputeVisible`：`search_` 非空 → `SearchPhrases(library_, search_, -1)`；否则
   `SearchPhrases(library_, L"", selected_category_)`。
6. `testutil.h` 加 `MakeTempDir`（`%TEMP%\fluxphrase-tests-<pid>-<n>`，`std::filesystem::create_directories`）、
   `RemoveTree`、`CountFilesMatching`。

**Step 4 变异证明**：删掉「保存失败回滚」分支 ⇒ `session_save_failure_rolls_back_memory` 必须红；
`WriteFileAtomic` 改成直接 `CreateFileW(path, ...)` 截断 ⇒ `atomic_write_failure_keeps_old_bytes` 必须红。
还原并复跑绿。

**Step 5 复跑绿 + 提交**：期望 83 tests；`feat(m2): atomic persistence and session write-through`

---

### Task 3：ImportExport 预演 / 损失统计 / 目标备份

**Files**：`ImportExport.h/.cpp`、`test\test_import_export.cpp`。

**Interfaces**
- Consumes：`phrasecore::ImportFluxing` / `ExportFluxing` / `LoadFluxingYaml` / `SaveFluxingYaml`、
  `fluxmanager::BackupFile`。
- Produces：`PreviewImport`、`ExportToFile`、`ImportPreview{ candidate, summary, incoming }`、
  `ExportSummary{ exported, skipped_empty, dropped_code, hierarchy_dropped }`。

**Step 1 写失败测试**（真实代码节选）

```cpp
TEST_CASE(import_preview_counts_without_mutation) {
  phrasecore::Library current;
  std::vector<phrasecore::FluxingPhrase> incoming{
      {L"你好", L"问候"}, {L"早上好", L"问候"}, {L"", L"问候"}, {L"你好", L"问候"}};
  fluxmanager::ImportPreview pv;
  std::wstring err;
  CHECK(fluxmanager::PreviewImport(current, incoming, &pv, &err));
  CHECK(pv.summary.imported == 2);
  CHECK(pv.summary.skipped_empty == 1);
  CHECK(pv.summary.skipped_duplicate == 1);
  CHECK(pv.summary.categories_created == 1);
  CHECK(current.phrases.empty());          // 预演不动原库
  CHECK(pv.candidate.phrases.size() == 2);
}

TEST_CASE(export_reports_losses_and_roundtrips) {
  phrasecore::Library lib;
  lib.AddCategory(L"父", 0);
  lib.AddCategory(L"子", 1);            // 层级 ⇒ 导出丢层级
  lib.AddPhrase(L"你好", 2);
  lib.phrases[0].code = L"nihao";        // code ⇒ 导出丢失
  lib.AddPhrase(L"", 2);                 // 空 content ⇒ 跳过
  const std::wstring dir = testutil::MakeTempDir(L"fp-export");
  const std::wstring target = fluxmanager::JoinPath(dir, L"out.yaml");
  fluxmanager::ExportSummary sum;
  std::wstring err;
  CHECK(fluxmanager::ExportToFile(lib, target, /*backup_existing=*/false, &sum, &err));
  CHECK(sum.exported == 1);
  CHECK(sum.skipped_empty == 1);
  CHECK(sum.dropped_code == 1);
  CHECK(sum.hierarchy_dropped);
  std::vector<phrasecore::FluxingPhrase> back;
  CHECK(phrasecore::LoadFluxingYaml(target, back));
  CHECK(back.size() == 1);
  CHECK(back[0].text == L"你好");
  CHECK(back[0].category == L"子");
  testutil::RemoveTree(dir);
}

TEST_CASE(export_backup_keeps_original_bytes) {
  const std::wstring dir = testutil::MakeTempDir(L"fp-export-bak");
  const std::wstring target = fluxmanager::JoinPath(dir, L"out.yaml");
  CHECK(testutil::WriteFileBytes(target, "old-target"));
  phrasecore::Library lib;
  lib.AddPhrase(L"新", 0);
  fluxmanager::ExportSummary sum;
  std::wstring err;
  CHECK(fluxmanager::ExportToFile(lib, target, /*backup_existing=*/true, &sum, &err));
  CHECK(testutil::CountFilesMatching(dir, L"out.yaml.bak-*") == 1);
  CHECK(testutil::FindFileBytes(dir, L"out.yaml.bak-*") == "old-target");
  testutil::RemoveTree(dir);
}
```

**Step 2 确认红**：C1083。

**Step 3 实现**

1. `PreviewImport`：`candidate = current`；`ImportFluxing(candidate, incoming)` 得 `ImportReport`；
   `hierarchy_dropped` 不参与导入统计；不改 `current`。
2. `ExportToFile`：`ExportFluxing(lib)` → 统计 `exported/skipped_empty/dropped_code`；
   `hierarchy_dropped = 存在 parent_id != 0 的分类`；`backup_existing && 目标存在` → `BackupFile`；
   写 `target + L".tmp-export"`（`SaveFluxingYaml`）→ `MoveFileExW(REPLACE_EXISTING|WRITE_THROUGH)`；
   失败清临时文件并报错。
3. UI 无关：本任务不引入 windows.h。

**Step 4 变异证明**：`ExportToFile` 去掉 `dropped_code` 累加 ⇒ `export_reports_losses_and_roundtrips` 红；
`backup_existing` 恒 false ⇒ `export_backup_keeps_original_bytes` 红。还原复跑绿。

**Step 5 复跑绿 + 提交**：期望 93 tests；`feat(m2): import preview and loss-aware export`

---

### Task 4：管理器窗口骨架 + Layout + 树/列表/搜索/空态

**Files**：`Layout.h/.cpp`、`test\test_layout.cpp`、`ManagerWindow.h/.cpp`、`UiSupport.h/.cpp`、
`main.cpp`（创建会话 + 懒创建窗口）、`tools\m2-window-probe.ps1`。

**Interfaces**
- Consumes：`fluxmanager::Session`、`phrasescore` 只读库。
- Produces：窗口类 `FluxPhraseManagerWindow`；子控件 ID §9.3；`UiMetrics MetricsForDpi(int)`、
  `ManagerLayout ComputeLayout(int, int, const UiMetrics&)`；探针脚本。

**Step 1 写失败测试**（`test\test_layout.cpp`，真实代码）

```cpp
TEST_CASE(layout_stays_inside_client) {
  const auto m = fluxmanager::MetricsForDpi(96);
  const auto l = fluxmanager::ComputeLayout(900, 600, m);
  CHECK(l.search.left >= m.padding && l.search.right <= 900 - m.padding);
  CHECK(l.tree.right <= l.list.left);          // 不重叠
  CHECK(l.list.right <= 900 - m.padding);
  CHECK(l.list.bottom <= l.status.top);
  CHECK(l.status.bottom <= 600);
}

TEST_CASE(layout_min_size_keeps_positive_rects) {
  const auto m = fluxmanager::MetricsForDpi(96);
  const auto l = fluxmanager::ComputeLayout(320, 200, m);
  CHECK(l.list.right > l.list.left);
  CHECK(l.tree.right > l.tree.left);
  CHECK(l.empty_label.right > l.empty_label.left);
}

TEST_CASE(layout_scales_with_dpi) {
  const auto a = fluxmanager::MetricsForDpi(96);
  const auto b = fluxmanager::MetricsForDpi(144);
  CHECK(b.search_height > a.search_height);
  CHECK(b.padding > a.padding);
  CHECK(b.row_height > a.row_height);
}

TEST_CASE(layout_empty_label_centered_in_list) {
  const auto m = fluxmanager::MetricsForDpi(96);
  const auto l = fluxmanager::ComputeLayout(800, 500, m);
  const int list_center = (l.list.left + l.list.right) / 2;
  const int label_center = (l.empty_label.left + l.empty_label.right) / 2;
  CHECK(std::abs(list_center - label_center) <= 2);
}
```

**Step 2 确认红**：C1083。

**Step 3 实现**

1. `Layout`：padding 8/12/16（96/120/144 dpi 线性取整）、search 高 28@96、状态栏 24@96、
   树宽 `max(160, client_w * 28 / 100)`、最小列表宽 120；`ManagerLayout{search, tree, list, status, empty_label}`。
2. 窗口：`RegisterClassExW`（`CS_HREDRAW|CS_VREDRAW`，`hIcon` 用 app 图标或 `IDI_APPLICATION`）；
   `WM_CREATE` 建五个子控件；`WM_SIZE` 调 `ComputeLayout` + `MoveWindow`；
   `WM_DPICHANGED` 重设字体与布局；`WM_CLOSE` → `ShowWindow(SW_HIDE)`。
3. 树：根「全部短语」(-1) +「默认分类」(0) + 分类节点（按 `sort` 递归）；`TVN_SELCHANGED` →
   `Session::SetSelectedCategory`；`Session` 变更后 `RefreshTree()`（`TVM_GETCOUNT` 可读）。
4. 列表：`LVS_REPORT | LVS_SINGLESEL?` 用多选（`LVS_SHOWSELALWAYS`），两列；`Session::visible()` 重填；
   `LVM_GETITEMCOUNT` 为探针判据。
5. 搜索框：`EM_SETCUEBANNER` =「搜索短语…」；`EN_CHANGE` → `Session::SetSearch`；搜索态禁用 1104/1105。
6. 空态：`IDC_EMPTY` STATIC 显示/隐藏由 `visible().empty()` 决定；状态栏 `SB_SETTEXT` 显示
   `共 N 条 / 分类 M 个`，错误时追加最近错误。
7. `UiSupport`：`CreateUiFont(dpi)`（`SPI_GETNONCLIENTMETRICS` + `CreateFontIndirectW`）、
   `TaskDialogWrap(...)`、`SetStatusText`。
8. main：解析 `--data-dir` → `config_path` → `LoadConfig`（沿用 M1 备份/写默认）→
   `LoadLibrary(phrases_path)`（缺文件视为空库，不备份）→ `Session` → `TrayHost.Start`；
   托盘「管理编辑器」/双击 → `ShowManager()`（懒创建）。
9. `tools\m2-window-probe.ps1`：`-DataDir -ExpectTree -ExpectList [-ExpectEmptyText]`；
   `FindWindowW("FluxPhraseManagerWindow")` 轮询 ≤10s；`GetDlgItem` 取 2001/2002/2003/2004；
   `TVM_GETCOUNT=0x1105`、`LVM_GETITEMCOUNT=0x1004`、`WM_GETTEXT=0x000D`；结束时 `WM_COMMAND 1003` 退出；
   输出 `[PASS]/[FAIL]/[SKIP]`，失败 `exit 1`。

**Step 4 复跑绿 + 探针取证**

```powershell
pwsh -NoProfile -File tools\m2-window-probe.ps1 -DataDir build\probe-empty -ExpectTree 2 -ExpectList 0 -ExpectEmptyText
```

空库目录 `build\probe-empty` 先删干净（`--data-dir` 首次运行会写默认 `config.yaml`，属预期）；
再跑 `build\probe-seeded`（用 Task 7 的 `--import` 或手工放 `phrases.yaml`）验证 `ExpectList 4`。
期望 103 tests；提交 `feat(m2): manager window shell with tree, list and search`

---

### Task 5：CRUD 对话框 + DialogLogic

**Files**：`DialogLogic.h/.cpp`、`test\test_dialog_logic.cpp`、`PhraseDialog.h/.cpp`、
`CategoryDialog.h/.cpp`、`ManagerWindow.cpp`（命令接线）。

**Interfaces**
- Consumes：`Session`、`Library::FindCategory/FindPhrase`。
- Produces：`Trim`、`ValidatePhrase`、`ValidateCode`、`ValidateCategoryName`、
  `IsDuplicateCategoryName`、`MoveWithin`；两个对话框窗口类。

**Step 1 写失败测试**（真实代码节选）

```cpp
TEST_CASE(validate_phrase_requires_content) {
  std::wstring msg;
  CHECK(fluxmanager::ValidatePhraseText(L"   ", &msg) == fluxmanager::FieldError::EmptyContent);
  CHECK(!msg.empty());
  CHECK(fluxmanager::ValidatePhraseText(L"  你好  ", &msg) == fluxmanager::FieldError::None);
  CHECK(fluxmanager::Trim(L"  你好  ") == L"你好");
}

TEST_CASE(validate_code_rejects_newline) {
  std::wstring msg;
  CHECK(fluxmanager::ValidateCode(L"ni\nhao", &msg) == fluxmanager::FieldError::MultilineContent);
  CHECK(fluxmanager::ValidateCode(L"ni hao", &msg) == fluxmanager::FieldError::None);
  CHECK(fluxmanager::ValidateCode(L"", &msg) == fluxmanager::FieldError::None);
}

TEST_CASE(validate_category_name_rejects_empty_and_duplicate) {
  phrasecore::Library lib;
  lib.AddCategory(L"问候", 0);
  std::wstring msg;
  CHECK(fluxmanager::ValidateCategoryName(L"  ", &msg) == fluxmanager::FieldError::EmptyCategoryName);
  CHECK(fluxmanager::IsDuplicateCategoryName(lib, 0, L"问候", 0));
  CHECK(!fluxmanager::IsDuplicateCategoryName(lib, 0, L"工作", 0));
}

TEST_CASE(move_within_handles_boundaries) {
  const std::vector<int64_t> ids{5, 6, 7};
  CHECK(fluxmanager::MoveWithin(ids, 5, -1) == ids);           // 顶部不动
  CHECK(fluxmanager::MoveWithin(ids, 7, +1) == ids);           // 底部不动
  CHECK(fluxmanager::MoveWithin(ids, 6, -1) == (std::vector<int64_t>{6, 5, 7}));
  CHECK(fluxmanager::MoveWithin(ids, 6, +1) == (std::vector<int64_t>{5, 7, 6}));
  CHECK(fluxmanager::MoveWithin(ids, 99, +1) == ids);          // 不存在不动
}
```

**Step 2 确认红**：C1083。

**Step 3 实现**

1. 对话框：`RegisterClassExW` + `CreateWindowExW(WS_EX_DLGMODALFRAME, ..., owner)`；
   自建模态循环：`EnableWindow(owner, FALSE)` → `ShowWindow` → `GetMessage/IsDialogMessage/TranslateMessage/DispatchMessage`
   直到 `done` 标志 → `EnableWindow(owner, TRUE)`；ESC = 取消，Enter = 确定（多行 Edit 时 Enter 不提交）。
2. 短语对话框：内容（多行 `EDIT`，`ES_MULTILINE|ES_AUTOVSCROLL|WS_VSCROLL`）、编码（单行）、
   分类下拉（`CBS_DROPDOWNLIST`，含「默认分类」）。确定前 `ValidatePhraseText` + `ValidateCode`；
   错误用内联 STATIC 红字，不弹框。
3. 分类对话框：名称 + 父级下拉（含「（顶级）」）；重名 → 警告确认（TaskDialog）而非硬拒。
4. 删除分类：TaskDialog 展示「N 条短语归默认分类、M 个子分类提升为顶级、不可撤销」；确认后
   `Session::DeleteCategory`。
5. 命令路由：1101/1102/1103/1201/1202/1203/1301；编辑/删除要求列表或树有选中，否则置灰
   （`WM_INITMENUPOPUP`）。编辑后 `RefreshList` 并保持原 id 选中。

**Step 4 复跑绿 + 探针**：`m2-window-probe.ps1` 增 `-OpenPhraseDialog`：`WM_COMMAND 1101` →
轮询 `FindWindowW("FluxPhrasePhraseDialog")` 存在 → `WM_CLOSE` 关闭 → 进程仍存活。
期望 112 tests；提交 `feat(m2): phrase and category dialogs with validation`

---

### Task 6：排序 UI（上移/下移 + 拖拽）与持久化

**Files**：`DragSort.h/.cpp`、`ManagerWindow.cpp`（1104/1105、`LVN_BEGINDRAG`、`TVN_BEGINDRAG`）、
`test\test_dialog_logic.cpp`（补 `MoveWithin` 用例，若 Task 5 已含则不加）。

**Interfaces**
- Consumes：`Session::ReorderPhrases/ReorderCategories`、`MoveWithin`。
- Produces：命令 1104/1105 行为契约；拖拽落点 → 新顺序 → Session。

**Step 1 写失败测试**（真实代码，补 Session 层排序持久化）

```cpp
TEST_CASE(session_reorder_phrases_persists_order) {
  const std::wstring dir = testutil::MakeTempDir(L"fp-reorder");
  const std::wstring path = fluxmanager::JoinPath(dir, L"phrases.yaml");
  phrasecore::Library lib;
  lib.AddCategory(L"问候", 0);
  lib.AddPhrase(L"一", 1);
  lib.AddPhrase(L"二", 1);
  lib.AddPhrase(L"三", 1);
  fluxmanager::Session s(lib, path);
  CHECK(s.ReorderPhrases(1, {3, 1, 2}));
  phrasecore::Library loaded;
  CHECK(phrasecore::LoadLibrary(path, loaded));
  CHECK(loaded.FindPhrase(3)->sort == 1);
  CHECK(loaded.FindPhrase(2)->sort == 3);
  testutil::RemoveTree(dir);
}

TEST_CASE(session_reorder_rejects_search_state_order) {
  phrasecore::Library lib;
  lib.AddCategory(L"问候", 0);
  lib.AddPhrase(L"一", 1);
  lib.AddPhrase(L"二", 1);
  fluxmanager::Session s(lib, L"unused.yaml");
  s.SetSearch(L"一");
  // 搜索态下 visible 是子集，顺序变更必须由 UI 拦截；Session 只接受精确置换
  CHECK(!s.ReorderPhrases(1, {2, 1, 3}));
}
```

**Step 2 确认红**：断言失败（Session 尚无 `ReorderPhrases` 转发 / 拒绝路径缺失）。

**Step 3 实现**

1. `Session::ReorderPhrases(category_id, ids)` 转发 `library_.ReorderPhrases`，经 `Mutate` 写穿；
   前置条件：`search_.empty()`，否则直接失败并置 `last_error = L"搜索状态下不能排序"`（UI 也应禁用命令）。
2. 1104/1105：取选中项在 `visible()`（必须是完整分类视图）中的位置 → `MoveWithin` 得到 id 序列 →
   `Session::ReorderPhrases`；成功后恢复选中并 `EnsureVisible`。
3. 拖拽：`LVN_BEGINDRAG` 记录源 index → `SetCapture` → `WM_MOUSEMOVE` 用
   `ListView_InsertMarkHitTest` + `ListView_SetInsertMark` 画插入线 → `WM_LBUTTONUP` 计算目标 index →
   `MoveWithin` → `Session::ReorderPhrases` → `ReleaseCapture`。拖到列表外 = 取消。
4. 树拖拽：`TVN_BEGINDRAG` + `TreeView_SetInsertMark`；仅同父级，跨父级在状态栏提示
   「请用『编辑分类』修改上级」并取消。
5. 搜索态 / 空列表：1104/1105 与拖拽入口直接返回。

**Step 4 复跑绿 + 脚本取证**（真实持久化，非仅单测）

```powershell
# 用 Task 7 的 headless 导入铺 4 条夹具，再启动 UI，Down 选中首项，Alt+Up 无位移、Alt+Down 下移
pwsh -NoProfile -File tools\m2-acceptance.ps1 -OnlyReorder
```

判据：命令后 `phrases.yaml` 中两条 sort 互换；重启后再跑探针，列表顺序不变。拖拽（鼠标）标记手工
验证并在报告中截图/记录。

期望 116 tests；提交 `feat(m2): reorder commands and in-process drag sorting`

---

### Task 7：导入导出 UI + headless CLI（`--import` / `--export`）

**Files**：`ImportExportUi.h/.cpp`、`Headless.h/.cpp`、`main.cpp`（CLI 分支）、
`tools\m2-acceptance.ps1`（导入导出段）。

**Interfaces**
- Consumes：`PreviewImport`、`ExportToFile`、`Session::ReplaceLibrary`、`LoadFluxingYaml`。
- Produces：菜单 1001/1002；`RunHeadless(const Options&) -> int`；ASCII 结果行
  `IMPORT ok imported=.. skipped_duplicate=.. skipped_empty=.. categories_created=..` /
  `EXPORT ok exported=.. skipped_empty=.. dropped_code=.. hierarchy_dropped=0|1`。

**Step 1 写失败测试**：headless 属进程级行为，用验收脚本作为判据（不放单测）；单测补
`Session::ReplaceLibrary` 落盘与「导入后重启仍在」：

```cpp
TEST_CASE(replace_library_persists_and_recomputes_visible) {
  const std::wstring dir = testutil::MakeTempDir(L"fp-replace");
  const std::wstring path = fluxmanager::JoinPath(dir, L"phrases.yaml");
  phrasecore::Library empty;
  fluxmanager::Session s(empty, path);
  phrasecore::Library next;
  next.AddCategory(L"问候", 0);
  next.AddPhrase(L"你好", 1);
  CHECK(s.ReplaceLibrary(next));
  CHECK(s.visible().size() == 1);
  phrasecore::Library loaded;
  CHECK(phrasecore::LoadLibrary(path, loaded));
  CHECK(loaded.categories.size() == 1);
  testutil::RemoveTree(dir);
}
```

**Step 2 确认红**：`Session` 无 `ReplaceLibrary`。

**Step 3 实现**

1. 导入 UI：`GetOpenFileNameW`（filter `Fluxing 短语 (*.yaml)\0*.yaml\0所有文件 (*.*)\0*.*\0`）→
   `LoadFluxingYaml` 失败 → TaskDialog 报错（含路径）→ `PreviewImport` → TaskDialog 展示
   imported/duplicate/empty/categories + 「现有数据将先备份为 phrases.yaml.bak-…」→ 确认后
   `BackupFile`（现有文件非空）+ `Session::ReplaceLibrary(pv.candidate)`。
2. 导出 UI：`GetSaveFileNameW` → 目标存在 → TaskDialog（`TDF_VERIFICATION_FLAG_CHECKED`，
   verification text「导出前备份目标文件」）→ `ExportToFile(lib, target, checked, ...)` →
   结果 TaskDialog 列出 exported 与三项损失计数。
3. headless：`RunHeadless` 在 guard 之后、托盘之前执行；
   `--import` = 载库 → `LoadFluxingYaml` → `PreviewImport` → 备份 → `ReplaceLibrary` → 打印 ASCII；
   `--export` = 载库 → `ExportToFile` → 打印 ASCII；错误打印 `IMPORT error <code>` 并返回 3。
4. 输出：优先 `GetStdHandle(STD_OUTPUT_HANDLE)` 有效时 `WriteFile`（UTF-8），否则 `AttachConsole`；
   headless 模式**不弹 MessageBox**（避免卡住脚本）。
5. 更新 `kUsage`：补 `--data-dir/--import/--export` 与退出码表（用 `\r\n` 保持控制台换行）。

**Step 4 复跑绿 + 取证**

```powershell
$t='build\m2-cli'; Remove-Item -Recurse -Force $t -ErrorAction SilentlyContinue
& .\build\Release\FluxPhrase.exe --data-dir $t --import .\test\fixtures\sample-phrases.yaml; "IMPORT_EXIT=$LASTEXITCODE"
& .\build\Release\FluxPhrase.exe --data-dir $t --import .\test\fixtures\sample-phrases.yaml; "IMPORT2_EXIT=$LASTEXITCODE"
& .\build\Release\FluxPhrase.exe --data-dir $t --export build\m2-cli\out.yaml; "EXPORT_EXIT=$LASTEXITCODE"
```

判据：两次导入均 0，第二次不产生重复条目（库内仍 4 条）；`out.yaml` 可被再次导入；`phrases.yaml`
字节无 BOM 且含 `version: 1`。期望 120 tests；提交 `feat(m2): import/export UI and headless CLI modes`

---

### Task 8：二次启动唤起 + 托盘菜单 + 关闭语义

**Files**：`src\tray\include\fluxtray\Tray.h`、`src\tray\src\Tray.cpp`、`TrayHost.h/.cpp`、`main.cpp`、
`ManagerWindow.cpp`（`SetOnOpenManager` 接线）。

**Interfaces**
- Consumes：M1 `SingleInstanceGuard`。
- Produces：`fluxtray::kHostWindowClass`、`kOpenManagerMessage`、`PostOpenManagerToExisting(int timeout_ms)`、
  `TrayHost::SetOnOpenManager(std::function<void()>)`。

**Step 1 写失败测试**：进程级，用探针（`m2-window-probe.ps1 -SecondInstance`）作为判据：

```powershell
# A 已运行（管理窗口隐藏或未创建）→ 启动 B → B 退出码 0 → A 的管理窗口 IsWindowVisible=true
```

**Step 2 确认红**：B 退出码 0 但 A 无窗口（M1 行为）。

**Step 3 实现**

1. `Tray.h`：`inline constexpr wchar_t kHostWindowClass[] = L"FluxPhraseTrayHost";`、
   `inline constexpr UINT kOpenManagerMessage = WM_APP + 2;`、
   `bool PostOpenManagerToExisting(int timeout_ms = 1000);`（FindWindowW 后 `PostMessageW`，20×50ms 重试）。
2. `TrayHost`：`SetOnOpenManager`；`HandleMessage` 命中 `kOpenManagerMessage` → 回调；
   托盘双击（`WM_LBUTTONDBLCLK`）同样触发；菜单加「管理编辑器」（ID 1401）。
3. main：guard 失败 → `PostOpenManagerToExisting()` 成功则 `return 0`，失败按 M1 写 error 日志 `return 0`。
4. 关闭语义：`WM_CLOSE` → `ShowWindow(SW_HIDE)`；「文件 → 退出」与托盘「退出」→ 隐藏 + `DestroyWindow`
   + `PostQuitMessage(0)`；会话已在每次变更写穿，退出不再二次落盘（避免覆盖外部修改）。

**Step 4 复跑绿 + 取证**：A 进程 pid 稳定、B 退出码 0、A 窗口可见；再关窗口（`WM_CLOSE`）后
`IsWindowVisible=false` 但进程仍存活，证明「关闭=隐藏」。提交 `feat(m2): activate manager window from second instance`

---

### Task 9：真机验收脚本 `tools\m2-acceptance.ps1` + 报告

**Files**：`tools\m2-acceptance.ps1`、`docs\m2-acceptance-report-2026-12-04.md`。

**Interfaces**
- Consumes：全部 Task 0–8 产物。
- Produces：可复跑验收；`[PASS]/[FAIL]/[SKIP]` 行 + 非零退出码；报告含逐项证据路径。

**步骤（脚本硬编码顺序，失败即停）**

1. 预检：`fluxphrase.exe` 进程数 = 0；`build\Release\FluxPhrase.exe` 存在；`--help` 退出码 0 且
   重定向输出含 `--data-dir`（`Start-Process -RedirectStandardOutput`）。
2. 空库首启：`build\m2-acc\empty` 干净启动 → 探针 `ExpectTree 2 / ExpectList 0 / ExpectEmptyText` →
   `[PASS] empty-state`；关窗后进程仍存活（关闭=隐藏）→ 发 1003 退出。
3. 导入：`--import test\fixtures\sample-phrases.yaml` 退出 0 → `phrases.yaml` 存在且 `version: 1`，
   4 条短语 / 2 个分类（`Select-String -Pattern '^  - content:'` 计数）→ 重复导入退出 0 且计数不变。
4. 导出：`--export build\m2-acc\out.yaml` 退出 0 → `out.yaml` 4 条；再导入到 `build\m2-acc\roundtrip`
   → 4 条、`code` 全空（有损已发生且被记录）→ `[PASS] export-lossy-roundtrip`。
5. UI 建增删改：启动 `--data-dir build\m2-acc\ui` → 探针确认窗口 → `SendInput`：`Ctrl+N` → 键入
   `验收短语`（`KEYEVENTF_UNICODE`）→ `Enter` → 列表计数 +1；`F2` 改名 → 计数不变、YAML 文本更新；
   `Del` 确认删除 → 计数 -1；每步失败标 `[FAIL]` 并记录 `GetForegroundWindow` 实值。
6. 重启不丢：kill 进程 → 重启 → 探针 `ExpectList` 与删除后一致 → 读 YAML 比对 → `[PASS] persistence`。
7. 排序持久化：铺 4 条 → `Down` 选中首项 → `Alt+Down` → YAML 顺序变化 → 重启 → 顺序保持 →
   `[PASS] reorder-persist`。
8. 真实样本：`%APPDATA%\Fluxing\phrases.yaml` 存在性检查 → ABSENT ⇒
   `[SKIP] real-fluxing-sample (M0 W1 未闭合；补验：文件出现后跑 --import 该路径并核对条目数)`。
9. 汇总：`PASS=n FAIL=0 SKIP=1`，任一 `[FAIL]` → `exit 1`；全部记录写 `build\m2-acc\summary.txt`。

**判据要求**：每条至少有「好样本 + 坏样本」对照——第 2 步另跑一个非空目录证明 `ExpectList 0` 会失败；
第 7 步先跑一次不按键的对照，证明 YAML 顺序不会自己变。报告须写清 SKIP 原因与补验路径。

提交 `test(m2): real-machine acceptance for manager window and persistence`

---

### Task 10：M2 报告与收口 handoff

**Files**：`docs\handoff-m2-2026-12-04.md`、`docs\m2-acceptance-report-2026-12-04.md`（补终稿结论）、
台账 `.superpowers\sdd\plan-m2-manager-window-2026-12-04\progress.md`。

**内容要求**

1. 计划 vs 实际：Task 0–9 的提交、测试计数、变异证明记录、探针/验收日志路径。
2. 四项验收逐条结论 + 证据路径；SKIP 项写明原因、补验命令、责任人（用户侧）。
3. 仍然未做的事：M3 热键、M4 注入、M5 设置、真实 Fluxing 样本、打包发布。
4. 偏差与裁决：worker/verifier 的偏离裁定、计划修订记录（M2-A1–A3）。
5. 下一里程碑建议（M3）与已知风险（输入法/窗口焦点、注入时序 Hide→INJECT）。
6. 收口前核对：`git status --porcelain -uall` 仅用户草稿、`git remote` 空、进程数 0、门禁绿。

提交 `docs(m2): closeout handoff for manager window milestone`

## 11. 验收矩阵（v2 四项 → 证据）

| v2 验收项 | 自动化证据 | 手工/说明 |
|---|---|---|
| 增删改分类/短语重启不丢 | Task 9 步骤 5–6（SendInput + YAML 比对 + 重启探针计数） | 分类重命名/删除用对话框走查一次 |
| 拖拽排序持久化 | Task 6/9：`Alt+Down` 改序 → YAML sort → 重启保持 | 真实鼠标拖拽 + 树内拖拽各一次（截图） |
| 导入导出走通真实样本 | Task 9 步骤 3–4（`sample-phrases.yaml` 往返 4 条、损失计数） | 真实 `%APPDATA%\Fluxing\phrases.yaml` **ABSENT** ⇒ `[SKIP]`，补验命令写入报告 |
| 空库首启有引导文案 | Task 9 步骤 2（`WM_GETTEXT` 精确匹配固定文案） | 144 dpi 下各看一次居中/换行 |

「真实样本」口径诚实声明：`test\fixtures\sample-phrases.yaml` 是逐字复刻 Fluxing 导出格式的仓库夹具，
**不是**用户机器上的真实数据；M0 W1 未闭合期间不得声称「真实样本已跑通」。

## 12. 自审记录

| # | 检查项 | 结论 |
|---|---|---|
| 1 | 范围 vs `v2:234-236`：分类树/列表/CRUD/拖拽/导入导出/四项验收 | 全部有 Task 映射，无遗漏 |
| 2 | 是否越界到 M3/M4/M5 | 无；热键/注入/设置明确排除 |
| 3 | 依赖方向：phrase-core 纯库、flux-manager 不链 user32 | 设计满足；app 独占 UI |
| 4 | 数据安全：单一写入口 + 原子写 + 回滚 + 备份 | Task 2/3 各有失败路径用例与变异证明 |
| 5 | 真实用户数据 | 全程 `--data-dir`；真实 Fluxing 文件只做存在性检查 |
| 6 | 字节约定 | §6.15 覆盖 .md/.cpp/.vcxproj/.manifest/.ps1 |
| 7 | 判据鉴别力 | Task 1/2/3 变异证明；Task 9 每条含坏样本对照 |
| 8 | 数字可复跑 | 测试数、日志路径、探针命令均写明；收口前独立复跑 |
| 9 | 未完成项诚实性 | 真实样本 SKIP + 补验路径；拖拽手工项标注 |
| 10 | M1 遗留 | 3 Minor/4 Info 仅记录，M2 不顺手改 |

## 13. 执行方式

1. 每个 Task 一轮：控制器派 worker（自含任务书，声明唯一写集）→ worker 自跑门禁 → verifier 独立复跑
   → 控制器抽验盘上产物 → 台账追加 → 下一个 Task。verifier 禁一切 git 写操作，审查文件由控制器落盘。
2. review 包 BASE 用派工前 HEAD（不用 `HEAD~1`）；`review-package` 走 Git Bash 绝对路径。
3. 门禁命令（跑前确认 `fluxphrase.exe` 进程数 = 0）：

```powershell
pwsh -NoProfile -File tools\build-and-test.ps1 2>&1 | Tee-Object -FilePath build\m2-taskN-gate.log | Select-Object -Last 10; "EXITCODE=$LASTEXITCODE"
```

4. 每 Task 提交信息前缀 `feat(m2)/test(m2)/docs(m2)`；不 amend、不 force-push、不 push。
5. 计划修订授权：worker 不得自行改任务边界；需要改时由控制器以 `M2-A<n>` 记入台账并在下一 Task 任务书
   中生效；影响验收口径的修订必须回报用户。
6. 里程碑完成定义：Task 0–10 全部有 verifier 结论、0 Critical / 0 Important、四项验收有证据或显式 SKIP、
   门禁 `== N tests, 0 failed ==`、`git status` 仅用户草稿、无未跟踪构建产物。
