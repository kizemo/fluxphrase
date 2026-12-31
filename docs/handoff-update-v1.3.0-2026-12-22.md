# Handoff: FluxPhrase 1.2.4 / 1.3.0 发布与手动检查更新（2026-12-22）

## 已完成
- 1.2.4（内存改动）：commit e1710d5，站点 1.2.4 已上线，GitHub Release v1.2.4。
- 1.3.0（「关于」页手动检查更新 + 下载 + SHA-256 校验 + 启动 NSIS 安装器）：
  - 版本号：`src/manager/include/fluxmanager/Version.h`、`src/app/FluxPhrase.manifest`、`src/app/fluxphrase-app.rc`、`installer/fluxphrase.nsi` 全部 1.3.0 / 1.3.0.0。
  - 代码：`src/app/src/SettingsDialog.h`（`exit_for_update`）、`src/app/src/SettingsDialog.cpp`（WinHTTP + BCrypt + 后台线程 + 状态机）、`src/app/src/main.cpp`（更新时退出主进程）、`src/config/include/fluxconfig/I18n.h`（17 条中英文案）。
  - 构建：`tools/build-and-test.ps1` BUILD_EXIT=0；phrase-core 134/0，text-sender 31/0；`build/Release/FluxPhrase.exe` 存在（日志 `reports/release-v1.3.0-build.log`）。
  - 安装包：`release/FluxPhrase-1.3.0-setup.exe`，485,978 B，SHA-256 `648638c6cf9ff6fbd47bba4b9bc056e3c8f6ea78e0b4f410d6f41907449ef9c1`（NSIS_EXIT=0）。
  - 站点：`site/fluxphrase/version.json` 已由 `tools/update-site-manifest.ps1` 更新为 1.3.0（history 首条 1.2.4），安装包与站点文件已 SFTP 上传，远端 md5+大小校验 OK；公网回读 version.json = 1.3.0，同 sha256；安装包 HEAD Content-Length=485978。
  - 提交：`c3924c2` "Release FluxPhrase 1.3.0 with manual update check"，已 `git push origin HEAD:main`。
  - GitHub Release：https://github.com/kizemo/fluxphrase/releases/tag/v1.3.0 （资产 FluxPhrase-1.3.0-setup.exe）。
  - README：`README.md`、`README.zh-CN.md` 徽章/安装包名/1.3.0 与 1.2.4 说明已更新并随 c3924c2 提交。

## 未验证（需真机）
- 1.3.0 实机点击「检查更新 → 更新 → UAC → 安装完成」全流程未点验。
- 更新按钮/状态文案在真实 DPI 下的观感未肉眼复核；英文拼接文案未逐条实机目检。
- 1.2.4 / 1.3.0 安装器真机安装观感未人工验收。

## 备注
- 用户原文写 1.0.1，实际线上为 1.2.3，为保持版本递增改为 1.2.4（内存改动）+ 1.3.0（更新功能）。
- 手动更新检测地址：`https://www.aiec.fun/fluxphrase/version.json`；不自动检查。
- 更新流程：下载到 `%TEMP%\FluxPhrase-update\FluxPhrase-<ver>-setup.exe`，校验 SHA-256 后 `ShellExecuteW(runas, /S)` 安装，成功后主进程退出。

---

# 追加：FluxPhrase 1.4.0（短语库导出 / 导入）— 2026-12-31

## 已完成

- 需求：为软件增加导出、导入功能，导出内容必须携带常用短语（正文 + 编码 + 分类归属）、短语分类（含层级 parent_id）、排序（sort）的完整信息。
- 导出格式：新增自有无损格式 `format: fluxphrase-library`（沿用 phrases.yaml 结构 + 格式标记），UTF-8 无 BOM、末尾换行。**不复用**既有 Fluxing YAML 导出路径（那条路径丢 code / sort / 层级 / 时间戳），既有 `ExportToFile` / `PreviewImport` 及其有损断言一律未改动，新能力走独立函数。
- 新增源文件：
  - `src/phrase-core/include/phrasecore/LibraryFile.h` + `src/phrase-core/src/LibraryFile.cpp`（序列化 / 解析）
  - `src/phrase-core/include/phrasecore/LibraryMerge.h` + `src/phrase-core/src/LibraryMerge.cpp`（合并）
  - `test/test_library_file.cpp`（14 个合成夹具用例）
- 改造既有文件：`src/manager/include/fluxmanager/ImportExport.h` + `src/manager/src/ImportExport.cpp`（`LibraryExportSummary` / `ExportLibraryToFile` / `LibraryImportPreview` / `PreviewLibraryImport`）、`src/manager/include/fluxmanager/Session.h` + `src/manager/src/Session.cpp`（`path()` / `ImportLibrary()`，沿用 Mutate 快照回滚）、`src/manager/include/fluxmanager/Paths.h` + `src/manager/src/Paths.cpp`（`SameFilePath`）、`src/app/src/ManagerWindow.h` + `src/app/src/ManagerWindow.cpp`（命令 ID 1001 导入 / 1002 导出，列表与树两个右键菜单都加）、`src/config/include/fluxconfig/I18n.h`（25 条中英文案）、`src/app/src/main.cpp`（CLI 分支前移到单实例互斥之前）。
- 语义决策：
  - 导入 = 合并，不静默覆盖用户库；界面先纯内存预演并显示统计，用户确认后才应用。
  - 空库导入走「原样恢复」（含 id），使「导出 → 导入」在空库上逐字等价。
  - 合并排序规则：目标分类原本为空 ⇒ 沿用源排序号；非空 ⇒ 追加到该分类末尾并保持源相对顺序；既有条目的 id / code / sort 一律不变。
  - 导出目标与正在使用的库文件相同时直接拒绝（命令行退出码 7，界面报错）。
- 版本推进到 1.4.0，四处版本源同步：`src/manager/include/fluxmanager/Version.h`、`src/app/FluxPhrase.manifest`、`src/app/fluxphrase-app.rc`、`installer/fluxphrase.nsi`。
- 发布说明：`docs/release-notes-v1.4.0.md`（面向用户文案：短语库导出与导入、导入前预演合并、不覆盖现有数据）。
- **发布修复**：1.3.0 存在「托盘 → 设置」在管理器窗口尚未创建时打不开设置卡的缺陷（`ShowSettingsDialog()` 开头 `if (owner == nullptr || !IsWindow(owner)) return false;`，而 `ManagerWindow::hwnd()` 只是 getter、不懒创建 ⇒ 托盘菜单回调传入空 owner ⇒ 卡片直接 return false）。1.4.0 已修：无 owner 时 instance 取 `GetModuleHandleW(nullptr)`、窗口无父窗口、位置落在光标所在显示器工作区中央（`MonitorFromPoint` + `GetMonitorInfoW`，兜底 `SPI_GETWORKAREA`），所有 `EnableWindow(owner, …)` 调用加 `has_owner` 守卫。修复文件：`src/app/src/SettingsDialog.cpp`（修改时间早于 build log 与 setup.exe ⇒ 已包含在已发布的 1.4.0 安装包内）。

## 已验证（数字均为盘上回读）

- 门禁 `tools\build-and-test.ps1`：`== 148 tests, 0 failed ==`（phrase-core = 原 134 + 新增 14）、`== 31 tests, 0 failed ==`（text-sender）、`APP: build\Release\FluxPhrase.exe (exists=True)`；日志 `reports\release-v1.4.0-build.log`。
  - 注：首轮门禁曾红过 2 项，根因是真机上旧的 1.3.0 实例仍持有单实例互斥体，非代码回归；停掉旧实例后复跑全绿。
- 安装包（**最终发布件，盘上回读**）：`release\FluxPhrase-1.4.0-setup.exe`，**507,077 B**，SHA-256 `F52C4625BE25C9D659F33E6A1D43A2E8BDA7B4EBC3DAB1F135B2EAB6245A065C`（NSIS_EXIT=0），包内 FileVersion / ProductVersion = 1.4.0；同批 `build\Release\FluxPhrase.exe` = 1,325,568 B，SHA-256 `37F84DEA0BB89F1F174B2CD1FBE412612D66B12F9687DC911413D8B12E354C77`。
  - 历史值（已作废，仅供追溯）：506,939 B / `90DD7BEE…`（含 owner 修复、**不含** DPI 修复的中间构建）；506,923 B / `69476E9A…`（更早的打包前产物）。
- 公网发布：`https://www.aiec.fun/fluxphrase/version.json` 回读 = 1.4.0、sha256 = `f52c4625…a065c`（应用端带 `?ts=` 抖动参数请求，永远取到新清单）；安装包已上传站点；GitHub Release v1.4.0 资产已 `--clobber` 覆盖为 507,077 B（`digest: sha256:f52c4625…`）。
- 真机静默安装：`D:\Program Files\FluxPhrase\FluxPhrase.exe` = 1,325,568 B，SHA-256 `37F84DEA…`（与本次构建逐位一致）；用户数据 `config.yaml` / `phrases.yaml` 保留（升级前后 SHA-256 完全一致，见下方真机升级链路条目）。
- headless 往返验收 **38 / 38 全通过**（脚本 `reports\acceptance-1.4.0-verify.py`，结果 `reports\release-v1.4.0-acceptance.md`）：导出退出码 0 / 文件生成 / 源库字节不变；无 BOM、末尾换行、format 标记、version；分类与短语逐字段一致；空库导入原样恢复 id+层级+排序+编码+时间戳；导出→导入→再导出逐字段一致（next_id 6=6）；合并（分类复用、新增 2 分类、子分类父级正确、旧条目 id/code/sort 不变、重复跳过、追加条目排在旧条目之后、新建空分类沿用源排序号、编码与时间戳照搬）；导入前自动备份；负向（导出写回活库 → 7、外来 format → 6、损坏文件 → 6、库缺失导出 → 4）。
- 界面点验（脚本 `reports\probe-1.4.0-menu.ps1` / `reports\probe-1.4.0-gui-flow.ps1`，证据 `reports\release-v1.4.0-menu-probe.txt` / `reports\release-v1.4.0-gui-flow.txt`）：列表右键菜单 8 项、树右键菜单 6 项，均含「导入短语库(1001)」「导出短语库(1002)」；`WM_COMMAND` 1002 → 保存框、1001 → 打开框；导出 → 弹「导出完成」，文案「已导出 5 条短语、3 个分类到：<路径>」，文件落盘 1,013 B（含 format 标记、5 个 code、8 个 sort、3 个 parent_id）；导入 → 确认框（是 / 否，默认否）→ 点「是」→ 夹具库重写后仍 3 分类 / 5 短语 / 5 编码齐全，列表刷新。
- 验收汇总：`reports\release-v1.4.0-acceptance-summary.md`。
- **真机升级链路点验（v4 探针，日志 `reports\release-v1.4.0-update-flow-v4.txt`，A4/A5/A6 全 PASS）**：探针确认运行在 Default 桌面、进程已提权（`elevation=ELEVATED`）、公网清单与本地安装包 SHA-256 一致；在 1.3.0 上经「管理器窗口 → WM_COMMAND 1401 → 设置卡」打开关于页成功（client 735×882、dpi=168、可见子控件 15→2）；点「检查更新」后下载 `%TEMP%\FluxPhrase-update\FluxPhrase-1.4.0-setup.exe`，**bytes=506,939、SHA-256 与公网清单逐位一致**；应用退出、安装器接管、程序文件被 1.4.0 替换（真机 `FluxPhrase.exe` SHA-256 = `276223F7214E59FCB1D418C43B4442043EDF16A903F5DE1680B86F1B4FEE24CC`）；升级前后 `config.yaml` / `phrases.yaml` **SHA-256 完全一致**（用户数据零损伤）。
  - **口径提醒**：上面这次 v4 点验量到的是 **506,939 B 的中间构建**（含 owner 修复、不含 DPI 修复）。**最终发布件是 507,077 B / `F52C4625…`**（见本节「安装包」条目与文末「1.4.0 真机复验收口」章节）；两者不要混用。**最终发布件已另由 v5 探针在真机上重跑完整升级流程并 PASS（exit 0）**，见文末「台账订正 + 发布脚本加固 + 最终发布件全流程复验」章节，日志 `reports\release-v1.4.0-update-flow-v5.txt`。
- **托盘图标 / 菜单排查结论链**（证据 `reports\diag-tray-icon.txt`、`reports\release-v1.4.0-tray-route-v5.txt`、`-v6`、`-v7`、`-v8`）：① FluxPhrase 托盘图标不在可见托盘条，被折叠在 Win11「显示隐藏的图标」溢出面板内（`reports\diag-tray-icon.ps1`）；② v5 在溢出面板中定位到图标（`class=SystemTray.NormalButton`）并**真实右键成功弹出托盘菜单**（窗口类 `#32768`，3 个菜单项，命令 ID 1001/1002/1003 齐全），v5 仅卡在 `GetMenuItemRect`；③ v6 崩在全桌面 UIA `FindAll(Descendants, TrueCondition)`（`E_UNEXPECTED 0x8000FFFF`）；④ v7 因溢出面板**此前已被打开**而再次点击 chevron 把它关掉；⑤ v8 因用类名匹配 `*Overflow*`/`*NotifyIcon*` 永远匹配不到真实类名 → 误判「面板未开」→ 再点 chevron → 图标消失。
- **v9 的失败根因（探针缺陷，非产品缺陷）**：v9 用「元素名字含 flux」在所有顶层窗口子树里搜托盘图标，结果命中 MiniMax Code 自己窗口里的**对话文本节点**（该节点 name 含 FluxPhrase、class 是 CSS 类名而非 `SystemTray.NormalButton`）→ 对着聊天窗口点了右键 → 托盘菜单自然弹不出来。v10 已把定位条件改为「class 以 `SystemTray` 开头 + 名字含 Flux」，并保留「先找图标、找不到才点 chevron」的 toggle 规避。**教训：UI 自动化找托盘图标必须按类名（`SystemTray*`）限定，不能按名字模糊匹配。**

## 未验证（明确留白，不得当作已完成）

- **管理员授权弹窗（环境限制，无法点验）**：本机 UAC 已禁用（`EnableLUA=0`、`ConsentPromptBehaviorAdmin=5`、`PromptOnSecureDesktop=0`），提权安装不会弹管理员同意框 ⇒ 本轮只验证了「**提权静默安装成功 + 版本号变更 + 程序文件被替换 + 用户数据字节不变**」，**没有点验过 UAC 弹窗本身**；文档、站点说明与对外文案都不得声称点验过管理员授权弹窗。
- ~~界面观感：真实 DPI 下的排版、配色、更新按钮与状态文案未肉眼复核~~ → **已完成**：见文末「1.4.0 真机复验收口」章节（168 DPI 下设置页 / 关于页 /「已是最新版本 (v1.4.0)」三张截图均已肉眼复核；抓屏全程在 Default 桌面，未进影刀虚拟桌面，且未抢占前台）。
- 导入确认框里的统计数字（新增分类 / 新增短语 / 跳过重复）未肉眼核对——确认框确实弹出且「是」可点，但 TaskDialog 文本控件未被探针枚举到。
- 导入完成后的状态栏 / 提示气泡文案未点验。
- 真机 `phrases.yaml` 真实内容（身份证号 / 电话 / 住址）未参与任何测试，未进入任何代码、文档或提交；所有破坏性验收都在合成夹具目录 `reports\fixture-1.4.0\` 内进行。

## 当前未提交状态（发布前须处理）

- 本轮提交 `0a7f53d` 的**盘上回读**（`git show --stat 0a7f53d`）：**111 个文件变更、+12,378 / -97 行**（其中修改 21 个、新增 90 个）；全部经**逐文件白名单** `git add` 暂存；全程未使用 `git add -A` / `git add .`。口径说明：此处以**提交对象**回读为准（`+12,378 / -97`）；此前记的 `+12,297` 是暂存区快照（`git diff --cached --stat`）的读数，提交时又带入了后续改动，已作废。
- 已跟踪文件被修改 **21 个**：`README.md`、`README.zh-CN.md`、`docs/handoff-update-v1.3.0-2026-12-22.md`、`installer/fluxphrase.nsi`、`site/fluxphrase/download.php`、`site/fluxphrase/version.json`、`src/app/FluxPhrase.manifest`、`src/app/fluxphrase-app.rc`、`src/app/src/ManagerWindow.cpp`、`src/app/src/ManagerWindow.h`、`src/app/src/SettingsDialog.cpp`、`src/app/src/main.cpp`、`src/config/include/fluxconfig/I18n.h`、`src/manager/include/fluxmanager/ImportExport.h`、`src/manager/include/fluxmanager/Paths.h`、`src/manager/include/fluxmanager/Session.h`、`src/manager/include/fluxmanager/Version.h`、`src/manager/src/ImportExport.cpp`、`src/manager/src/Paths.cpp`、`src/manager/src/Session.cpp`、`tools/update-site-manifest.ps1`。（`docs/release-notes-v1.4.0.md` 是**新增**文件，列在下一条，不计入「修改」。）
- 新增源码 / 测试 / 文档 6 个：`src/phrase-core/include/phrasecore/LibraryFile.h`、`src/phrase-core/include/phrasecore/LibraryMerge.h`、`src/phrase-core/src/LibraryFile.cpp`、`src/phrase-core/src/LibraryMerge.cpp`、`test/test_library_file.cpp`、`docs/release-notes-v1.4.0.md`。
- 其余暂存内容为 `reports/` 下的 1.4.0 探针（v5…v19）、日志、合成夹具（`reports/fixture-1.4.0/`）与截图（`reports/shots-1.4.0/`）——**夹具内无任何真实用户数据**（ID 号 / 手机号 / 身份证关键词全量检索 0 命中）。
- 仓库里大量历史未跟踪文件（`reports/m4`、`reports/m5`、`release/*.exe`、`docs/handoff-t*.md` 等）与本轮无关，**故意不纳入本次提交**。

# 追加：1.4.0 真机复验收口（DPI 修复 + CDN 缓存修正 + 重新发布）— 2026-12-31 晚

## 背景与目标

1.4.0 首版发布后，真机点验暴露**第二个缺陷**：从托盘菜单打开的设置卡在 168 DPI 屏上只有应有尺寸的 57%（实测 client 420×504，应为 735×882），且「关于」页因坐标失配点不中。本轮目标 = 修掉该缺陷 → 重新打包 → 真机复验 → 重新发布（站点 + GitHub Release）→ 回填文档。

## 本轮完成（含根因与做法）

- **缺陷二根因**：托盘路径下 `manager.dpi()` 拿到的是**尚未创建**的管理器窗口的 DPI（`dpi_` 仍为 0）⇒ 退回 96 ⇒ 设置卡按 96 DPI 渲染。
- **修复**（`src/app/src/SettingsDialog.cpp`）：新增匿名命名空间辅助 `int MonitorDpi(HMONITOR mon)`——动态取 shcore 的 `GetDpiForMonitor`（`_WIN32_WINNT=0x0600` 不声明它，故动态加载），取不到则退回 `GetDeviceCaps(GetDC(nullptr), LOGPIXELSY)`；`ShowSettingsDialog` 在**无 owner**（托盘路径）时用 `MonitorFromPoint(cursor)` 所在显示器的有效 DPI 覆盖 `dpi`，且覆盖发生在 `Scale(420, dpi)` **之前**。
- **重新打包**：门禁 `tools\build-and-test.ps1` = `== 148 tests, 0 failed ==` + `== 31 tests, 0 failed ==`，`APP: build\Release\FluxPhrase.exe (exists=True)`（日志 `reports\release-v1.4.0-build.log`）；NSIS 打包 `MAKENSIS_EXIT=0`（日志 `reports\release-v1.4.0-makensis.log`）。
- **真机静默安装**：`INSTALL_EXIT=0`，`D:\Program Files\FluxPhrase\FluxPhrase.exe` = 1,325,568 B、SHA-256 `37F84DEA0BB89F1F174B2CD1FBE412612D66B12F9687DC911413D8B12E354C77`，与本次构建**逐位一致**（证明装的就是新包）。
- **重新发布**：站点 `version.json` + 安装包已 SFTP 上传（远端 md5 + size 全 OK）；GitHub Release v1.4.0 正文已更新（新增「## 修复」/「## Fixes」两条面向用户的托盘修复说明），资产已 `--clobber` 覆盖为新包（`size 507077`、`digest sha256:f52c4625…`）。
- **CDN 缓存缺陷的发现与修正（本轮新增，属发布通道缺陷，不是应用缺陷）**：
  - 现象：上传后公网 `https://www.aiec.fun/fluxphrase/version.json` 仍回读**旧**内容（sha `90dd7bee…`、安装包 506,939 B），而源站已是新包。
  - 根因：Cloudflare 缓存静态文件 `Cache-Control: max-age=7200`（响应头 `CF-Cache-Status: HIT`）。应用端对**清单**请求带 `?ts=<GetTickCount64>` 抖动参数（永远新鲜），但安装包 URL 来自清单且**无抖动参数** ⇒ 命中 2 小时旧缓存 ⇒ 下载到旧包 ⇒ 与清单里的 SHA-256 不匹配 ⇒ 用户点「更新」会得到「更新文件校验失败（SHA-256 不匹配）」。
  - 修正一（`tools/update-site-manifest.ps1`）：清单里 `platforms.windows-x86_64.url` 改为 `"$siteUrl/${expectedName}?v=$cacheTag"`，`$cacheTag` 取安装包 SHA-256 前 12 位 ⇒ URL 与文件内容绑定，安装包一换缓存键就换；应用端把该 URL 原样使用、临时文件名仍由版本号派生（`FluxPhrase-<version>-setup.exe`），故不受影响。
  - 修正二（`site/fluxphrase/download.php`）：302 的 `Location` 追加 `?v=<filemtime>` ⇒ 网站下载按钮也不再命中旧缓存。
  - **修正三（本轮自踩并已修）**：PowerShell 里 `?` 是合法变量名字符，`"$siteUrl/$expectedName?v=$cacheTag"` 会把 `$expectedName?v` 当成一个未定义变量 ⇒ 生成的 URL 变成 `.../fluxphrase/=f52c4625be25`（404，**该错误版本已在公网存在过数分钟**）。正确写法必须用 `${expectedName}?v=...`（花括号界定变量名）。教训：拼 URL 里的 `?` 一定要写 `${var}?`。
- **文档**：README 双语、`docs/release-notes-v1.4.0.md`（面向用户文案，含托盘修复说明）、本 handoff 均已更新。

## 已验证（数字均为盘上 / 公网回读）

- **托盘全链真机复验（v19 探针，日志 `reports\release-v1.4.0-tray-route-v19.txt`）**：desktop = Default；app pid 297388、version 1.4.0；**manager window absent**（保证 owner 为空这条前置成立）；点 chevron 两轮打开溢出面板 → 定位到 `name=FluxPhrase`（rect 3143,1906 70×70）→ 真实右键 → 托盘菜单窗口 4196854、3 项、命令 ID **1001/1002/1003** 齐全 → UIA 取「设置」项 rect 3181,1980 220×36 → 点击 → **设置卡窗口 4262390、visible=True、owner=0x0、dpi=168** → **client = 735×882**（修复前 420×504）⇒ **PASS：无 owner 路径打开设置卡 + DPI 正确，两条缺陷同时消失**；再点「关于」页 → 可见子控件 15→2（页面切换判据）→ 点「检查更新」。
- **读图肉眼复核**（`reports\shots-1.4.0\`）：`20-tray-settings-140.png` = 设置页在 168 DPI 下正常排版（字号、控件宽度、留白均正常）；`21-about-page-140.png` = 关于页显示「FluxPhrase / 版本 1.4.0 / GitHub 仓库链接 / MIT License / 检查更新」；`22-uptodate-140.png` = 点检查更新后显示「**已是最新版本 (v1.4.0)**」；`20-tray-settings-140-96dpi-defect.png` = 修复前 96 DPI 的畸形排版（对照证据）。
- **公网应用更新通道端到端（模拟应用行为）**：取清单 `version.json?ts=<时间戳>` ⇒ version 1.4.0、sha256 `f52c4625be25c9d659f33e6a1d43a2e8bda7b4ebc3dab1f135b2eab6245a065c`、url `…/FluxPhrase-1.4.0-setup.exe?v=f52c4625be25`；按该 url 下载 ⇒ **507,077 B、SHA-256 `F52C4625BE25C9D659F33E6A1D43A2E8BDA7B4EBC3DAB1F135B2EAB6245A065C`** ⇒ **`UPDATE_FLOW_SHA_MATCH=True`**（SHA 一致，更新不会失败）。
- **公网网站下载通道端到端**：`download.php?file=FluxPhrase-1.4.0-setup.exe` ⇒ `302` + `Location: ./FluxPhrase-1.4.0-setup.exe?v=1798704546` + `Cache-Control: no-store, must-revalidate, no-cache, max-age=0, private` + `X-Latest-Version: 1.4.0`；跟随重定向下载 ⇒ **507,077 B、SHA-256 `F52C4625…`**（浏览器路径同样拿到新包）。
- **GitHub Release**：`https://github.com/kizemo/fluxphrase/releases/tag/v1.4.0`，publishedAt 2026-12-31T07:44:33Z，资产 `FluxPhrase-1.4.0-setup.exe` size 507077、digest `sha256:f52c4625…`；正文同时含中文「## 修复」与英文「## Fixes」两段。

## 未验证 / 明确留白

- **管理员授权（UAC）弹窗仍未点验**：本机 UAC 已禁用（`EnableLUA=0`、`ConsentPromptBehaviorAdmin=5`、`PromptOnSecureDesktop=0`），提权安装不弹同意框。已验证的只是「提权静默安装成功 + 版本号变更 + 程序文件被替换 + 用户数据字节不变」。**任何对外文案不得声称点验过 UAC 弹窗。**
- **直链静态安装包 URL**（`…/FluxPhrase-1.4.0-setup.exe`，不带任何参数）在 CDN 里最多还可能命中约 2 小时的旧缓存条目；应用与网站两条主路径已用内容指纹参数绕开，README / GitHub 链接指向 GitHub 资产（不受此影响）。
- **网站页面未做浏览器肉眼复核**：本轮只验证了 HTTP 层（清单、302、下载字节与哈希），没在浏览器里点按钮看渲染效果。
- 真机 `phrases.yaml` 真实内容（身份证号 / 电话 / 住址）未参与任何测试，未进入任何代码、文档或提交。
- 导入确认框里的统计数字（新增分类 / 新增短语 / 跳过重复）仍未肉眼核对（确认框确实弹出且「是」可点，但 TaskDialog 文本控件未被探针枚举到）。

## 下一步

1. ✅ 1.4.0 重新发布（站点 + GitHub Release）已完成并公网回读；✅ 托盘两条缺陷的真机复验已完成；✅ 文档已回填。
2. 若要彻底消除 CDN 缓存对**直链**的影响，需要在服务器 nginx 侧给 `/fluxphrase/*.exe` 与 `version.json` 加 `Cache-Control: no-cache`（服务器用的是 nginx，仓库里的 `.htaccess` 只是文档/兜底）；本轮未动服务器配置。**实测（2026-12-31 16:20）**：不带参数的 `https://www.aiec.fun/fluxphrase/version.json` 仍返回 `CF-Cache-Status: HIT` / `Cache-Control: max-age=7200` ⇒ 拿到的是**中间构建**的旧清单（sha `90dd7bee…`、安装包 URL 不带 `?v=`）；同 URL 加 `?ts=` 才是最终件。**应用端（`?ts=`）、网站页面（`?_=<时间戳>` + `cache:'no-store'`）、`download.php`（`no-store` + 302 带 mtime）三条路径均已免疫**，只剩手工访问不带参数的直链会在最长约 2 小时内拿到旧内容。
3. 可选：在有 UAC 的机器上补一次「点更新 → 弹管理员同意框 → 继续安装」的完整人工点验，并把结论回填本节。
4. 下一阶段功能方向（待用户定）：例如把导出/导入做成「一键整机迁移」（含 `config.yaml`），或给短语库加搜索 / 批量操作。

# 追加：台账订正 + 发布脚本加固 + 最终发布件全流程复验 — 2026-12-31 傍晚

## 背景与目标

1.4.0 收口后的自检留下三件尾项：① 清单生成脚本的回读校验拿同一个变量自比，历史上那次坏 URL（`…/fluxphrase/=f52c4625be25`）因此通过了校验；② handoff 里的改动统计与提交对象对不上；③ 真机升级链路只在**中间构建**（506,939 B）上点验过，**最终发布件**（507,077 B）没有走过「检查更新 → 更新 → 下载 → 校验 → 提权安装」全流程。本轮把这三件全部做掉。

## 本轮完成

### 1. 清单脚本加固（`tools/update-site-manifest.ps1`）

- **问题**：原回读校验是 `$check.platforms.$platformKey.url -ne $installerUrl`，拿它自己刚拼出来的字符串比 ⇒ 只要脚本自洽就一定通过，历史坏 URL 因此放行并上过公网。
- **做法**：回读校验拆成两层——① 仍与 `$installerUrl` 逐字比对（保持原语义）；② **新增四条与拼装过程无关的结构断言**（只依据「站点根 + 期望文件名 + 12 位内容指纹」计算）：路径段必须以 `.exe` 结尾；必须以 `/FluxPhrase-<版本>-setup.exe` 结尾；必须位于 `https://www.aiec.fun/fluxphrase/` 之下；查询串必须严格是 `?v=<12 位小写 hex>`。
- **判别性测试**（`reports/probe-manifest-url-assert.ps1`，纯 ASCII，正负两例，日志 `reports/release-v1.4.0-manifest-assert.txt`）：
  - 正例：脚本按现状运行 ⇒ **退出码 0**，生成 `https://www.aiec.fun/fluxphrase/FluxPhrase-1.4.0-setup.exe?v=f52c4625be25`（在临时目录里跑，仓库里的 `site/fluxphrase/version.json` **未被改动**，已用 `git status` 复核）。
  - 负例：把同一脚本的 URL 拼接**改回历史 bug 写法**（`"$siteUrl/$expectedName?v=…"`）⇒ 脚本报错退出（exit 1），错误信息正是 `Installer URL must point at an .exe file: https://www.aiec.fun/fluxphrase/=f52c4625be25`。
  - 结论：**ALL_PASS**（断言有牙：它能当场拦下这次真实发生过的坏 URL）。
- **本轮自己踩的同类坑（已修）**：新增报错文案最初写成 `"... $expectedName: $checkUrlPath"`，PowerShell 把 `$expectedName:` 当成带盘符的变量引用 ⇒ 脚本 ParseError ⇒ 正例直接失败；已改成 `${expectedName}:`。教训与历史坑同源：**变量名后面紧跟 `:` 必须用 `${}` 界定**。

### 2. handoff 数字订正（盘上回读）

- `git show --stat 0a7f53d` ⇒ **111 个文件变更、+12,378 / -97 行**（其中修改 21 个、新增 90 个）。原文写的 `+12,297` 是**暂存区快照**（`git diff --cached --stat`）的读数，提交时又带入了后续改动，已作废。
- 「已跟踪文件被修改 21 个」的**数量本身是对的**，但清单里**多列了一个 `docs/release-notes-v1.4.0.md`**——它是**新增**文件（下一行已单独列出）⇒ 已从「修改」清单移除，两处口径对齐。

### 3. 最终发布件上的真机升级全流程复验（v5 探针，exit 0，全 PASS）

- 探针：`reports/probe-1.4.0-update-flow-v5.ps1`（由 v4 复制并改三处：日志改名、**公网清单改用 `?ts=` 读取**、托盘路线的 B2 由致命失败改为 SKIP 并指向 v19 探针）；日志 `reports/release-v1.4.0-update-flow-v5.txt`。
- **为什么 v4 探针第一次跑出来 `sha256 match = False`**：v4 用**不带参数**的 `https://www.aiec.fun/fluxphrase/version.json` 读清单 ⇒ 命中 CDN 旧缓存 ⇒ 拿到**中间构建**的 sha `90dd7bee…`；而应用端自己带 `?ts=` ⇒ 拿到的是最终件 sha ⇒ 两边对不上。**这是探针的读数缺陷，不是产品缺陷**（同一轮日志里应用实际下载到的就是 507,077 B / `F52C4625…`）。v5 改带 `?ts=` 后：清单 sha = `F52C4625…`、本地安装包 = 507,077 B / `F52C4625…`、下载物 = 507,077 B / `F52C4625…` ⇒ **bytes match = True / sha256 match = True**。
- v5 全流程结果：
  - 起点：自动静默装 **1.3.0**（`installed file version = 1.3.0`）；桌面 = Default；进程 = ELEVATED；
  - 用户数据快照：`config.yaml` sha `3681F15F…`、`phrases.yaml` sha `A835B269…`（只记哈希，**不打印内容**）；
  - A3：管理器窗口 → 设置卡 → 关于页（client **735×882**、dpi=**168**、可见子控件 15→2）；
  - A4：点「检查更新 → 更新」⇒ 下载 **507,077 B**、SHA-256 `F52C4625…`，与公网清单**逐位一致**；
  - 界面证据：`reports\shots-1.4.0\11-after-check.png` = 升级前 1.3.0 的关于页在下载过程中显示「**正在下载更新… 98%**」与「更新」按钮（v5 探针本次运行的截图）。
  - A5：应用退出 → 安装器接管 → 程序文件被替换 ⇒ `installed file version = 1.4.0`，真机 `FluxPhrase.exe` sha `37F84DEA…` = 本次构建 `build\Release\FluxPhrase.exe` sha `37F84DEA…`（same=True）；
  - A6：升级前后 `config.yaml` / `phrases.yaml` **SHA-256 完全一致**（same=True）⇒ **用户数据零损伤**；
  - B1：新装的 1.4.0 启动后**管理器窗口不存在**（保证「无 owner」前置成立）；B2 托盘路线在本探针里偶发打不开溢出面板 ⇒ 记为 SKIP，该路线由专用探针 `probe-1.4.0-tray-route-v19.ps1` 在**同一构建**上 PASS（735×882 + 「已是最新版本 (v1.4.0)」截图）。
- 证据文件：`reports/release-v1.4.0-update-flow-v5.txt`（最终件）、`reports/release-v1.4.0-update-flow-v4-run1.txt`（第一次跑的原始日志，保留备查）。

### 4. 新发现：公网**不带参数**的清单仍在命中 CDN 旧缓存

- 2026-12-31 16:20 复测：`https://www.aiec.fun/fluxphrase/version.json`（无参数）⇒ `CF-Cache-Status: HIT`、`Cache-Control: max-age=7200` ⇒ 返回的是**中间构建**的清单（sha `90dd7bee…`、安装包 URL 不带 `?v=`）；同 URL 加 `?ts=` ⇒ 才是最终件（sha `f52c4625…`、URL 带 `?v=f52c4625be25`）。
- 影响面：三条主路径都安全——**应用端**（清单带 `?ts=`）、**网站页面**（`version.json?_=<时间戳>` + `cache:'no-store'`）、**download.php**（`no-store` + 302 带 mtime）；只有**手工访问不带参数的直链**（清单或 `…/FluxPhrase-1.4.0-setup.exe`）会在最长约 2 小时内拿到旧内容。
- 处置：仓库内没有 Cloudflare 清理通道（`tools/` 下无 purge 脚本），服务器用 nginx ⇒ 彻底解决需在服务器侧加 `Cache-Control: no-cache`（见「下一步」第 2 条）。**本轮未动服务器配置。**

## 本轮产物

- **本轮工具坑（可复用）**：本机 `git push` 走本地代理 `http://127.0.0.1:7897` 时 **TLS 握手失败**（`schannel` 与 `openssl` 两种后端都失败；直连 `github.com:443` 也挂起），但 `gh api` 完全正常 ⇒ 最后一个提交改用 **GitHub REST API** 推送：按本地对象逐个建 blob → tree → commit（作者、提交者、日期、message **逐字段照抄**），得到与本地**完全相同的 commit SHA**（`123d4356144fae955e61fd247400de50759a0fa0`），再 PATCH `git/refs/heads/main` 快进 ⇒ **本地与远端零分叉**，无需 `git fetch`（fetch 同样走不通）。

- `tools/update-site-manifest.ps1`：新增 4 条 URL 结构断言 + 分层回读校验（纯 ASCII）。
- `reports/probe-manifest-url-assert.ps1`：断言的正负用例脚本（纯 ASCII）。
- `reports/release-v1.4.0-manifest-assert.txt`：断言测试日志（ALL_PASS）。
- `reports/probe-1.4.0-update-flow-v5.ps1` + `reports/release-v1.4.0-update-flow-v5.txt`：最终发布件上的真机升级全流程探针与日志（exit 0）。
- `reports/release-v1.4.0-update-flow-v4-run1.txt`：v4 探针第一次跑的原始日志（保留备查）。
- `docs/handoff-update-v1.3.0-2026-12-22.md`：本节 + 前文数字订正。

## 未验证 / 明确留白

- **UAC 弹窗仍未点验**（本机 UAC 已禁用）：已验证的仍只是「提权静默安装成功 + 版本号变更 + 程序文件被替换 + 用户数据字节不变」，**任何对外文案不得声称点验过 UAC 弹窗**。
- **导入确认框里的统计数字**（新增分类 / 新增短语 / 跳过重复）仍未肉眼核对。
- **网站页面未做浏览器肉眼复核**（本轮仍只验证了 HTTP 层）。
- **直链静态 URL**（不带任何参数）最长约 2 小时仍可能命中旧缓存条目（见上第 4 条）。
- 真机 `phrases.yaml` 真实内容（身份证号 / 电话 / 住址）未参与任何测试，未进入任何代码、文档或提交。

## 下一步（承接上文，优先级已更新）

1. ✅ 本轮三件尾项已完成：清单脚本加固 + 断言正负测试、台账数字订正、**最终发布件**上的真机升级全流程复验（exit 0）。
2. 唯一能根治直链缓存的动作：**服务器 nginx 侧给 `/fluxphrase/*.exe` 与 `version.json` 加 `Cache-Control: no-cache`**（需服务器权限；应用端与网站端已免疫）。
3. 可选：在有 UAC 的机器上补一次「点更新 → 弹管理员同意框 → 继续安装」的完整人工点验，并把结论回填本节。
4. 下一阶段功能方向（待用户定）：把导出/导入做成「一键整机迁移」（含 `config.yaml`），或给短语库加搜索 / 批量操作。

---

# 追加：侧栏留白 + 分类滑动指示器 + 1.5.0 发版 — 2026-12-31 晚

## 背景与目标

用户 2026-12-31 指令：① 先读完本交接文档并自行掌握背景/已验证/留白/下一步，再从「下一步」里挑一项推进；② 左侧栏分类第一行菜单（「全部短语」根节点）太挤，**加约 8px 左侧边距**；③ 为**分类切换**加**滑动指示器**交互；④ 升级版本号 → 打包发版 → commit/push 提交 GitHub → 更新 README（**文档里要插入软件界面截图**）；⑤ 本机 `git push` 经本地代理 TLS 握手失败 ⇒ **改用 `gh api` 推送同一 commit 对象**。

本轮选择的是上文「下一步」第 4 条（下一阶段功能方向），方向由用户指定为侧栏 UI 打磨 + 发版。第 2 条（服务器 nginx `no-cache`）与第 3 条（UAC 点验）**本轮仍未做**，留白继续挂在「下一步」里。

## 本轮完成

### 1. 侧栏第一行左留白 +8px（`src/manager/src/Layout.cpp`）

- `inset_l` 由 `Scale(2, dpi)` 改为 `Scale(10, dpi)` ⇒ 整棵分类树左内缩 +8px，第一行「全部短语」与侧栏边缘之间出现 8px 呼吸空间。
- **为什么是整棵树内缩而不是只给根节点加内边距**：Win32 TreeView 没有「单节点左内边距」这个能力，想让第一行单独缩进就只能自绘整棵树；内缩 +8px 的副作用恰好给指示器腾出一条**不被树控件占用**的留白槽，指示器画在这条槽里不会压住任何文字或图标。
- 布局来源：`l.tree.left = sidebar.left + inset_l`。

### 2. 分类切换滑动指示器（`src/app/src/ManagerWindow.{h,cpp}`）

- **形态**：侧栏左缘留白槽里的一颗**强调色圆角胶囊**（`fluxui::kAccent` = RGB(0,113,227)），x = `sidebar.left + Scale(3,dpi)`、宽 `Scale(4,dpi)`、上下内缩 `Scale(4,dpi)`、圆角 `Scale(2,dpi)`。
- **归属父窗口自绘**：`PaintChrome` 里画在侧栏底色之上，**不新建窗口类** ⇒ 没有命中测试/鼠标穿透风险，也不吃 TreeView 的绘制。
- **动画**：父窗 `WM_TIMER`（16 ms 一帧）驱动 `AnimateIndicator()`，**指数逼近** `diff/3`；`diff == 0` 时 `KillTimer` 停表。
- **锚点**：树选中项整行矩形（`TreeView_GetItemRect(..., TRUE)`，树客户区坐标）换算到父窗客户区坐标（`target = layout_.tree.top + ir.top`）。
- **触发规则**：`OnTreeSelection` → `UpdateIndicator(true)` **动画滑动**；`RefreshTree`（树重建）、`Layout()`（缩放/改尺寸）、树的 `WM_VSCROLL`/`WM_MOUSEWHEEL`（滚动）→ `UpdateIndicator(false)` **直接落位**，避免树重建后胶囊从旧位置飞过去。

### 3. 版本号推进到 1.5.0

- `src/manager/include/fluxmanager/Version.h` → `L"1.5.0"`；`src/app/FluxPhrase.manifest` → `version="1.5.0.0"`；`src/app/fluxphrase-app.rc`（`1,5,0,0` ×2、`"1.5.0"` ×2、注释 `(1.5.0)`）；`installer/fluxphrase.nsi` 8 处（`OutFile "..\release\FluxPhrase-1.5.0-setup.exe"`、`VIProductVersion "1.5.0.0"`、`BrandingText "FluxPhrase 1.5.0"` 等）。
- 脚本：`reports/bump-1.5.0-version.ps1`。

### 4. 门禁全绿（盘上回读 `reports/release-v1.5.0-build.log`）

- `== 148 tests, 0 failed ==`（phrase-core）、`== 31 tests, 0 failed ==`（text-sender）、`APP: F:\soft\00selfmade\fluxphrase\build\Release\FluxPhrase.exe (exists=True)`、`GATE_EXIT=0`。

### 5. UI 探针 PASS（`reports/probe-1.5.0-ui4.ps1` → `reports/release-v1.5.0-ui-probe.txt`）

- 验收方式**不依赖树句柄**：用 `WM_KEYDOWN VK_DOWN` 改变选中行，切换后**立刻连拍**裁剪帧，逐帧在「留白槽 x 带」扫强调色得到胶囊位置、在「树内 x 带」扫强调色得到选中行高亮带。
- 实测：`PILL_ROW_SEQUENCE(pill/row)=221/265 -> 253/265 -> -1/265 -> 266/265 -> 268/265 -> 268/265 …`；`PILL_Y_UNIQUE=221,253,266,268`（**4 个取值且单调下行 = 胶囊确实在滑**）；`ROW_CHANGED=True PILL_MOVED=True FINAL_ALIGNED=True`；`RESULT=PASS`。
- 前三版探针的失败原因已定位并修掉（见「本轮工具坑」）。

### 6. 发布物料（全部盘上回读）

| 物件 | 数值 |
| --- | --- |
| 安装包 `release/FluxPhrase-1.5.0-setup.exe` | **507,675 B**；SHA-256 `7D931C2BD2D1B52F8C9C91AE02C13B926FABE6B6DD713E3F4172FFF9E5913493`；makensis exit 0（`reports/release-v1.5.0-makensis.log`：`Total size: 507675 / 1465948 bytes (34.6%)`） |
| 便携 exe `build/Release/FluxPhrase.exe` | **1,327,104 B**；SHA-256 `A629AABE872D85148DB6BD3EC37A39411824BA19E30A6D756CBAB56F0EFED492` |
| 站点清单 `site/fluxphrase/version.json` | version `1.5.0`、sha `7d931c2b…`、`https://www.aiec.fun/fluxphrase/FluxPhrase-1.5.0-setup.exe?v=7d931c2bd2d1`、history 7 条（首条 1.4.0） |
| 站点上传 | `python tools/upload-fluxphrase-site.py` ⇒ 全部文件 + 1.5.0 安装包上传，远端 md5 + size 校验全 OK、`UPLOAD_EXIT=0` |
| 公网回读 | `https://www.aiec.fun/fluxphrase/version.json?ts=<时间戳>` ⇒ version=1.5.0、sha 一致、URL 带 `?v=` |
| GitHub Release | `v1.5.0` 已发布（资产 `FluxPhrase-1.5.0-setup.exe`）⇒ https://github.com/kizemo/fluxphrase/releases/tag/v1.5.0 |

- **站点安装包二进制不入库**（与 1.4.0 一致）：`git ls-files site/` 只含 `.htaccess`、3 个 php、`index.html`、`version.json`；入库的只有 `site/fluxphrase/version.json`。
- 发布说明：`docs/release-notes-v1.5.0.md`（中文段 + 追加英文段 `## Install / ## Sidebar breathing room / ## Sliding indicator / ## Compatibility`）。

### 7. 界面截图（文档用图）

- `docs/screenshots/zh-main.png`（**53,584 B** / 1155×945）、`docs/screenshots/en-main.png`（**51,998 B** / 1155×945）。
- 两张都取自**合成夹具**（`reports/fixture-1.5.0-ui` / `reports/fixture-1.5.0-ui-en`，英文夹具用英文分类名与英文短语）：均为「全部短语 / All Phrases」根节点选中、右侧完整 12 条短语、**左侧留白槽可见强调色胶囊**、状态栏显示 v1.5.0；两张图均已**读图肉眼复核**通过。
- 脚本：`reports/shot-1.5.0-screens.ps1`；中间帧在 `reports/shots-1.5.0/`。

### 8. README 双语更新（`reports/patch-1.5.0-readme.ps1`）

- `README.md`：徽章 `version-1.4.0` → `version-1.5.0`；`en-main.png` 的 alt 改为提到滑动指示器；新增段落 `**A sidebar that shows where you are.**`；安装包名 → `FluxPhrase-1.5.0-setup.exe`；新增 `**Version 1.5.0**` 条目（置于 1.4.0 条目之上）。
- `README.zh-CN.md`：徽章同上；`zh-main.png` alt 改为「左侧带滑动指示器的分类栏…」；新增段落 `**侧栏会告诉你选中了谁。**`；安装包名改 1.5.0；新增 `**1.5.0**` 打磨分类侧栏：…` 条目。
- 两份 README 里的界面图都已换成**本轮新截图**（含滑动指示器）。

### 9. 提交与推送（`git push` 不可用 ⇒ `gh api` 推同一 commit 对象）

- 提交 `b37563fe1ca2b281914357f9f09bd9a1f25b7b28`，tree `29901b99a0dfc96a78796e70c9031dc9e2e5af30`，parent `6802c22578574dd48d533de15fd4689bca2f3c4b`，作者/提交者 `kizemo <kizemo@users.noreply.github.com>`，日期 `2026-12-31T19:26:55+08:00`，message `Release FluxPhrase 1.5.0 with sidebar padding and sliding category indicator`；**13 files changed, +247 / -77**（逐文件白名单 `git add`，**未用** `git add -A` / `git add .`；`reports/`、`release/` 与历史未跟踪文件一律未提交）。
- 暂存清单（提交对象回读）：M `README.md`、M `README.zh-CN.md`、A `docs/release-notes-v1.5.0.md`、M `docs/screenshots/en-main.png`、M `docs/screenshots/zh-main.png`、M `installer/fluxphrase.nsi`、M `site/fluxphrase/version.json`、M `src/app/FluxPhrase.manifest`、M `src/app/fluxphrase-app.rc`、M `src/app/src/ManagerWindow.cpp`、M `src/app/src/ManagerWindow.h`、M `src/manager/include/fluxmanager/Version.h`、M `src/manager/src/Layout.cpp`。
- **推送**：`git push` 依旧 TLS 握手失败（走本地代理 `http://127.0.0.1:7897`），改用新写的 **`reports/push-via-gh-api.py`**：按 blob → tree → commit（作者/提交者/日期/message **逐字段照抄**）在 API 侧重建对象，再 `PATCH /git/refs/heads/main` 快进。
  - 结果：远端 tree 与本地一致（`29901b99…`）、**GitHub 侧生成的 commit SHA 与本地完全相同**（`b37563f…`）、推送后 `GET /git/ref/heads/main` = `b37563f…` = 本地 `HEAD` ⇒ **本地与远端零分叉**；全程无需 `git fetch`（fetch 同样走不通）。日志 `reports/release-v1.5.0-push.txt`。
  - 本文档所在提交（紧随其后的第二个 commit）用**同一个脚本**推送，推送后远端 `main` 与本地 `HEAD` 一致，可用 `gh api repos/kizemo/fluxphrase/git/ref/heads/main` 回读核对。

## 本轮工具坑（可复用）

- **`TVM_GETNEXTITEM` 常量**：Windows SDK 实测是 `TV_FIRST + 10 = 0x110A`（**不是** `0x110C`，那是 `TVM_GETITEMRECT`）；`TVM_GETITEMCOUNT = 0x1105`。前两版探针把 `TVM_GETNEXTITEM` 写成 `0x1104` ⇒ 取到的节点恒为 0，**切换根本没发生**，却看起来像「指示器没动」。
- **跨进程拿不到 `HTREEITEM`**：`TVM_GETNEXTITEM` 在跨进程时返回 0 ⇒ 验收改为**不依赖树句柄**，用 `WM_KEYDOWN VK_DOWN` 驱动选中行。
- **DPI 虚拟化会毁掉抓帧**：探针线程必须先 `SetThreadDpiAwarenessContext(-4)`，否则 `GetWindowRect` 被虚拟化（1155×945 → 660×540），画面被裁成逻辑尺寸，坐标全部错位。
- **动画窗口极短**：切换后必须**立刻连拍**，先 `sleep 250 ms` 再拍会错过整段动画，只能看到静止终态。
- **编译错误 C2102「"&"要求左值」**：对函数返回的临时 `RECT` 取地址（`&IndicatorGutterRect()`）不合法 ⇒ 改成局部 `const RECT gutter = IndicatorGutterRect();`。
- **改文件优先用 `write`/`edit` 或 `reports/patch-*.ps1`**：`write` 改过的文件再被 bash/pwsh 改写后会拒绝覆盖（需先 `read`）；bash 里嵌套单引号极易被改坏 ⇒ README 这类批量替换统一走脚本并**断言每处恰好命中一次**。
- **不要在 bash 里 `cd`**：切过工作目录后再写文件会被本地安全策略拦下（"write/delete targets cannot be verified safely after a command working directory change"）⇒ 直接用仓库根相对路径。

## 本轮产物

- `src/manager/src/Layout.cpp`、`src/app/src/ManagerWindow.h`、`src/app/src/ManagerWindow.cpp`：留白 +8px、滑动指示器。
- `src/manager/include/fluxmanager/Version.h`、`src/app/FluxPhrase.manifest`、`src/app/fluxphrase-app.rc`、`installer/fluxphrase.nsi`：版本 1.5.0。
- `docs/release-notes-v1.5.0.md`、`docs/screenshots/zh-main.png`、`docs/screenshots/en-main.png`、`README.md`、`README.zh-CN.md`、`site/fluxphrase/version.json`。
- `reports/push-via-gh-api.py`：**通用**「用 GitHub API 推同一 commit 对象」脚本（读远端 ref → 逐 commit 建 blob/tree/commit → PATCH ref，SHA 不一致即报错退出）。
- 脚本与日志（本轮新增，均在未跟踪的 `reports/`）：`patch-1.5.0-ui.ps1`、`bump-1.5.0-version.ps1`、`probe-1.5.0-ui.ps1` / `-ui2.ps1` / `-ui3.ps1` / `-ui4.ps1`、`shot-1.5.0-screens.ps1`、`patch-1.5.0-readme.ps1`、`release-v1.5.0-build.log`、`release-v1.5.0-makensis.log`、`release-v1.5.0-ui-probe.txt`、`release-v1.5.0-push.txt`。

## 未验证 / 明确留白

- **UAC 弹窗仍未点验**（本机 UAC 已禁用，`EnableLUA=0`）：已验证的仍只是「提权静默安装成功 + 版本号变更 + 程序文件被替换 + 用户数据字节不变」，**任何对外文案不得声称点验过 UAC 弹窗**。
- **服务器 nginx 的 `Cache-Control: no-cache` 仍未做**（需服务器权限）：直链静态 URL（不带参数）最长约 2 小时仍可能命中旧缓存条目；应用端（清单带 `?ts=`）与网站端（`no-store`）已免疫。
- **网站页面仍未做浏览器肉眼复核**：本轮只验证到 HTTP 层（清单内容 + sha + URL 带指纹）。
- **导入确认框里的统计数字**（新增分类 / 新增短语 / 跳过重复）仍未肉眼核对。
- 真机 `phrases.yaml` 真实内容（身份证号 / 电话 / 住址）未参与任何测试，未进入任何代码、文档、截图或提交；本轮所有截图与探针都跑在**合成夹具**上。
- 滑动指示器**只在窗口不缩放、不滚动**的常规路径上做过自动验收；滚动/缩放后的「直接落位」分支有代码路径但**未单独做像素级验收**。

## 下一步（承接上文，优先级已更新）

1. ✅ 本轮完成：侧栏第一行 +8px 留白、分类切换滑动指示器、版本 1.5.0 打包发版（GitHub Release + 站点 + 清单）、README 双语更新并插入新截图、`gh api` 推送同一 commit 对象（本地与远端零分叉）。
2. 唯一能根治直链缓存的动作：**服务器 nginx 侧给 `/fluxphrase/*.exe` 与 `version.json` 加 `Cache-Control: no-cache`**（需服务器权限；应用端与网站端已免疫）。**本轮仍未做。**
3. 可选：在有 UAC 的机器上补一次「点更新 → 弹管理员同意框 → 继续安装」的完整人工点验，并把结论回填本节。**本轮仍未做。**
4. 下一阶段功能方向（待用户定）：把导出/导入做成「一键整机迁移」（含 `config.yaml`），或给短语库加搜索 / 批量操作。
5. 可选补强：给指示器的「滚动 / 缩放后直接落位」分支补一条像素级断言；网站页面用浏览器做一次肉眼复核。
