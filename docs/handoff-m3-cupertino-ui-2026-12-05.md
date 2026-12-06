# handoff-m3 — FluxPhrase Cupertino（苹果风）UI 实现收口

生成日期：2026-12-06
项目根：`F:\soft\00selfmade\fluxphrase`
分支：`m1-tray-config`（**无远端**，收口为单条本地 commit，不 push）

---

## 1. 必读文档（按顺序）

| 用途 | 全路径 |
|---|---|
| 权威计划（845 行，9 任务） | `F:\soft\00selfmade\fluxphrase\docs\plan-m3-cupertino-ui-2026-12-05.md` |
| 本轮台账（Task 1–9 全量日志） | `F:\soft\00selfmade\fluxphrase\.superpowers\sdd\plan-m3-cupertino-ui-2026-12-05\progress.md` |
| 设计规格（方案 A 原型＋对比度裁决） | `F:\soft\00selfmade\fluxphrase\docs\design\ui-proposals-2026-12-05\README.md` ＋ `a-cupertino.html` |
| 方案 A 原型图 | `F:\soft\00selfmade\fluxphrase\docs\design\ui-proposals-2026-12-05\shots\a-cupertino.png` |
| 前序交接（M2） | `F:\soft\00selfmade\fluxphrase\docs\handoff-m2-2026-12-05.md` |
| M2 台账（§21.20 验收清单来源） | `F:\soft\00selfmade\fluxphrase\.superpowers\sdd\plan-m2-manager-window-2026-12-04\progress.md` |

---

## 2. 背景

FluxPhrase 是一个 Windows 短语上屏工具（托盘常驻＋管理窗口）。M1/M2 建立了配置持久化、托盘、探针验收（`tools\m2-window-probe.ps1`）、输入验收（`.superpowers\sdd\input-verify.ps1`）、打包冒烟（`build\pack-smoke.ps1`）与整机验收（`tools\m1-acceptance.ps1`）。M2 的管理窗口是标准 Win32 界面（标题栏／菜单栏／蓝顶栏）。

用户从 5 个 UI 方向原型中**选定方案 A（Cupertino 苹果风）**，并下令：「现在请实现方案A的UI，同时修改功能，适配这个UI」。本轮即执行该指令。

---

## 3. 目标（计划 §Task 1–9）

1. 布局模块 Cupertino 化（TDD，保留 `== 120 tests, 0 failed ==` 计数）。
2. 新增主题层 `UiTheme.h`（色板／字形／圆角绘制）。
3. 管理窗口无边框卡片化：自绘圆角卡片、侧栏分类树＋计数、OwnerDraw 列表、底栏状态、＋新建／齿轮设置按钮、Esc 收托盘。
4. 短语编辑卡／分类编辑卡卡片化（保存／取消）。
5. 新建设置卡（上屏方式／日志级别／热键／数据目录）。
6. 热键 Alt+. 唤起／隐藏＋托盘设置入口接线＋设置即时生效。
7. 全量验收复跑（不改判据）。
8. 装机实测＋像素级截图取证。
9. 收口：handoff＋台账＋单条本地 commit。

**路线定案**：保留 Win32 真控件改造（SysListView32／SysTreeView32／EDIT 2001 等），**不引入 WebView2**；窗口类名与命令 ID 全部沿用既有契约（控件 2001–2005、设置卡 3101–3104、命令 1101/1102/1103/1401 等）。

---

## 4. 进度：Task 1–9 全部完成

| # | 任务 | 状态 | 关键证据 |
|---|---|---|---|
| 1 | 布局模块 Cupertino 化（TDD） | done | `build\gate-m3-red.log`（红：`== 120 tests, 3 failed ==`，8 条 FAIL 全在 test_layout）→ `build\gate-m3-t1.log`（绿：`== 120 tests, 0 failed ==`） |
| 2 | UiTheme.h＋UiSupport 改造 | done | `build\gate-m3-t2.log`；UiTheme.h 3004 B、UiSupport.cpp 1601 B |
| 3 | ManagerWindow 无边框卡片化 | done | `build\gate-m3-t3.log`；删除行 115 对 M2 保护标识符 **PROTECTED_HITS=0** |
| 4 | PhraseDialog／CategoryDialog 卡片化 | done | `build\gate-m3-t4.log`；两文件 PROTECTED_DEL=0 UNMATCHED=0 |
| 5 | SettingsDialog 新建 | done | `build\gate-m3-t5.log`；类 FluxPhraseSettingsDialog，控件 3101–3104 |
| 6 | TrayHost 热键＋main 接线 | done | `build\gate-m3-t6.log`；exe 哈希 24A61B40…（Task 8/7 同一产物） |
| 7 | 全量验收复跑 | done | `build\m3-t7-summary.txt`、`build\m3-t7-*.log`、`build\m3-t7-r1-rerun.log`、`build\m3-t7-iv-rerun.log` |
| 8 | exe 装机实测＋截图取证 | done | `build\m3-t8-capture2.ps1`／`.log`、`reports\m3\m3-t8-evidence2.txt`：**T8_RESULT=PASS** |
| 9 | 收口（handoff＋台账＋commit） | done | 本文件＋台账收口节＋单条本地 commit |

### 4.1 关键实现事实（源文件级）

- `src\manager\include\fluxmanager\Layout.h`＋`src\manager\src\Layout.cpp`：UiMetrics／ManagerLayout 换成 Cupertino 度量（toolbar/search/settings_button/new_button/sidebar/tree/list/status/empty_label）。
- `src\app\src\UiTheme.h`（新）：namespace fluxui；色板 kWindowBg F5F5F7／kSidebarBg ECECF1／kAccent 0071E3／kTextPrimary 1D1D1F 等；MDL2 字形 E721/E713/E710；MakeFont/FillRoundRect/DrawGlyph/DrawLine。
- `src\app\src\ManagerWindow.cpp`（1809 行）：WS_POPUP 圆角 region＋PaintChrome 自绘 toolbar/侧栏/底栏；搜索 EDIT（id 2001）EM_SETCUEBANNER「搜索短语」＋EM_SETMARGINS EC_LEFTMARGIN=Scale(30)（:741）；放大镜图标绘于 rc.left+Scale(8..28)（:1571–1574）；列表 OWNERDRAWFIXED 双行 56px；树 NM_CUSTOMDRAW；设置齿轮命令 1401（:748–755）；＋新建命令 1101；右键菜单 ShowListContextMenu 1102/1103/分隔/上移/下移（:1161–1183，搜索态 MF_GRAYED）；树菜单 1201/1202/1203（:1185–1195）；Esc→收托盘；2005 改隐藏 STATIC＋SetWindowTextW；底栏右「共 N 条 / 分类 M 个」（:1096–1102）。
- `src\app\src\PhraseDialog.cpp`／`CategoryDialog.cpp`：卡片化（白底、页眉 14px semibold、Save 蓝底圆角＋Cancel 白底描边）。
- `src\app\src\SettingsDialog.cpp`（新，17646 B）：类 FluxPhraseSettingsDialog；3101 mode combo／3102 level combo／3103 hotkey 只读 EDIT／3104 dir 只读 EDIT；TryAccept（:109–119）读双 combo，log_level 钳 0..3。
- `src\app\src\TrayHost.cpp`：RegisterHotKey(hwnd_,1,MOD_ALT,VK_OEM_PERIOD)（Alt+.，失败非致命），WM_HOTKEY(wp==1)→on_toggle_manager_，kOpenSettings→on_open_settings_，WM_DESTROY 幂等 UnregisterHotKey。
- `src\app\src\main.cpp`：open_settings lambda（保存后即时回写 cfg＋logger 最小级别＋manager.SetInjectMode）；kUsage 改「设置卡保存后即时生效」。

### 4.2 裁决要点（避免下轮重走）

- **不改判据、不放宽**：所有验收脚本 PASS/FAIL 表达式保持原样；Task 7 的两处红均为环境/期望构造问题，未改产品以求绿。
- **Task 7 裁决**：Step 5 双臂判别跳过（handoff-m2 无强制条款）；m1-acceptance 动真实 config 但自带备份＋字节级还原 ⇒ 接受不改脚本；负对照 n1/n2 保留；r1 红＝期望构造错误（Model.cpp:155–158 移动后按显示序重编号 sort=1..N，期望应为 `1,3,2,4`，已订正并重跑绿）；iv 红＝**锁屏环境红**（解锁重跑 ALL_PASS，非 M3 WS_POPUP 激活缺陷）。
- **Task 8 裁决**：改抓屏脚本不改产品；判据只加严不放松（属主 PID 闸门／置顶／屏幕 BitBlt／DPI 感知）。
- **Task 9 裁决**：台账被 `.superpowers\sdd\.gitignore:1:*` 命中 ⇒ **台账不进提交**，提交后追加并注明与计划 :834「含台账」原文的差异（沿 M2 §21.20 I 先例）。
- 用户草稿《FluxPhrase-Development-Plan.md》**不入库**。

---

## 5. 已验证 / 推断 / 未验证（严格区分）

### 5.1 已验证（有盘上证据）

- 门禁：`== 120 tests, 0 failed ==`，Task 1–6 各轮 exe 哈希均变化 ⇒ 非陈旧构建。
- Task 7 十二跑：p1-empty／p2-seeded／p3-dialog／p4-status／p5-search／r2-boundary／m1-accept／smoke-pack 全绿；r1 订正后重跑绿；n1/n2 负对照按期望红（鉴别力成立）；iv 解锁后 ALL_PASS。
- Task 8 装机实测：exe `build\Release\FluxPhrase.exe`，SHA256 `24A61B402FB3B998251D0AA9312A6D245D1E284DF5AD2438FF6F7D2C879187EF`，712192 B；夹具 `build\probe-m3-t8-v2`（config.yaml＋phrases.yaml）；DESKTOP=Default；SCREEN_PHYSICAL_WH=3840x2160；SCREEN_DPI=168；DPI_AWARE=True。
- Task 8 脚本判据全 [PASS]：控件 2001–2005 存在、2005 隐藏 STATIC、列表可见、编辑卡开→关→管理器存活、设置卡开、3101/3102 下拉可展开且项数正确、Esc 收托盘、Alt+. 唤出并二次截图、进程干净退出无残留。判定行 **T8_RESULT=PASS**，exit=0。
- 像素级证据（v2 PNG 指纹盘上回读）：
  - `m3-main-v2.png` 29692 B sha256 706AF53C5DE1DC01B9073B46E38F6B6C5652094B7A85BD945550496C1ACA108D
  - `m3-main-after-hotkey-v2.png` 30685 B sha256 40CFEDDC17EDC572F53A10D755463C3059AB4F4250A3596845261DF1574D4B11
  - `m3-edit-card-v2.png` 13725 B sha256 2C7F5D3F32EF56D907615D952DF2F7C779085579FA8F4B67F97927CCDCBB929F
  - `m3-settings-card-v2.png` 16471 B sha256 A35B79B657DD6C1854CB323E6C9E9BA7233853009C438983E82A8C17834DF7E4
  - `m3-context-menu-v2.png` 6257 B sha256 0C5CAB6E6FEF4B4EF94BB60AB443524CCC619D7B000261C715AA34E02898F74A
  - `m3-settings-dropdown3101-v2.png` 2900 B sha256 C2967F4F12387FE7D1A694C99442E0B10C91B0BEBCA56ACD40DAF9C0DDF2C27D
  - `m3-settings-dropdown3102-v2.png` 2867 B sha256 4657F31D7646DA02DF95AFD5A9993C1456F69DD50627F1A7F9DA21DE3381479A
- 界面内容（mcode-tools 多模态 ＋ 本地像素统计双通道交叉）：
  - 主窗：无标题栏／无菜单栏／无窗口按钮；侧栏「分类／全部短语(5)／默认分类／Greeting(4)／Work(1)」选中项蓝底白字；列表 5 行；底栏左「↑↓ 选择 · Enter 上屏 · Esc 收起 · Alt+. 唤起/隐藏」右「共 5 条 / 分类 2 个」；右上角 ＋新建与齿轮设置。
  - 编辑卡：标题「新建短语」、分类下拉（默认分类）、内容框（0 字）、编码框、底部右侧保存（蓝底圆角）＋取消（白底描边），无截断重叠。
  - 设置卡：上屏方式=剪贴板粘贴、日志级别=error、唤出热键=Alt+.、数据目录=夹具路径、底部右侧保存＋取消。
  - 右键菜单：编辑短语／删除短语／分隔线／上移／下移，无灰化项，与 ManagerWindow.cpp:1161–1183 吻合。
- 几何回读：MANAGER_RECT=1237,565,2602,1510；EDIT_RECT=1569,612,2269,1463；SETTINGS_RECT=1552,719,2287,1356；MENU_RECT=1630,684,1856,847；TREE_COUNT=4；STATUS_TEXT=共 5 条 / 分类 2 个；STATUS_HEX=E585B1203520E69DA1202F20E58886E7B1BB203220E4B8AA。

### 5.2 推断（证据支持但非直接测量）

- **搜索框「图标与占位文字重叠」是多模态误读，非产品缺陷**：本地像素统计显示图标墨迹 23–28 逻辑 px，占位文字自左边距 30 逻辑 px 起，间隙≈2 px 相邻不重叠（代码 :1571–1574 与 :741 互证）⇒ 判为观感微差，未改代码（避免触发全量复验收）。
- 下拉列表圆角/阴影缺失是 Win 原生 CBS_DROPDOWNLIST 渲染差异，属已知外观取舍，非缺陷。
- Task 7 的 iv 红为环境红而非代码红：依据是锁屏时 fg=0x0 贯穿、连脚本自身宿主窗口也无法前台、行中心全 -1 的级联症状，且解锁后同一脚本 ALL_PASS。

### 5.3 未验证（明确留白）

- **未经用户亲手目检**：像素证据由脚本驱动＋多模态通道产出，用户尚未肉眼确认观感。
- 非 175% 缩放／非 3840×2160 显示器下的布局未测；多显示器未测。
- 剪贴板上屏（sendinput 分支）本轮未做实机动作核验，仅确认设置卡可切值。
- 托盘图标右键菜单与设置入口的真人操作路径未做人工走查。
- M2 已验证修复本体「字节级不动」的保证只覆盖 Task 1–6 的删除行核对，未做全量快照 diff。

---

## 6. 证据路径全清单

- 台账：`F:\soft\00selfmade\fluxphrase\.superpowers\sdd\plan-m3-cupertino-ui-2026-12-05\progress.md`
- 计划：`F:\soft\00selfmade\fluxphrase\docs\plan-m3-cupertino-ui-2026-12-05.md`
- 门禁日志：`F:\soft\00selfmade\fluxphrase\build\gate-m3-{red,t1,t2,t3,t4,t5,t6}.log`
- Task 7：`F:\soft\00selfmade\fluxphrase\build\m3-t7-runner.log`、`m3-t7-summary.txt`、`m3-t7-{p1-empty,p2-seeded,p3-dialog,p4-status,p5-search,r1-movedown,r2-boundary,n1-negtree,n2-negdialog,iv-input,m1-accept,smoke-pack}.log`、`m3-t7-r1-rerun.log`、`m3-t7-iv-rerun.log`
- Task 8 脚本/日志：`F:\soft\00selfmade\fluxphrase\build\m3-t8-capture2.ps1`（22335 B，纯 ASCII 无 BOM）、`build\m3-t8-capture2.log`
- Task 8 证据：`F:\soft\00selfmade\fluxphrase\reports\m3\m3-t8-evidence2.txt`（T8_RESULT=PASS）
- v2 截图（有效，入库）：`F:\soft\00selfmade\fluxphrase\reports\m3\m3-*-v2.png`（7 个）
- v1 截图（**作废，未入库**，留盘仅供追溯）：`reports\m3\m3-main.png`、`m3-main-after-hotkey.png`、`m3-edit-card.png`、`m3-settings-card.png`、`m3-context-menu.png`、`m3-settings-dropdown3101.png`、`m3-settings-dropdown3102.png`
- 辅助分析：`build\m3-t8-ascii-v2.txt`、`build\m3-t8-searchbox.txt`、`build\m3-t8-vision-v2-readable.txt`
- 抓屏脚本 v1（作废）：`build\m3-t8-capture.ps1`、`build\m3-t8-capture.log`、`reports\m3\m3-t8-evidence.txt`

---

## 7. 本轮工具坑（下轮直接照抄，别重踩）

1. **抓屏脚本必须 DPI 感知**：脚本 DPI-unaware 时 GetWindowRect 返回虚拟化坐标、屏幕 DC 取物理像素 ⇒ 整幅截图错位（实测抓到浏览器商品后台）。修法：脚本开头 `SetProcessDpiAwarenessContext(-4)`，失败退 -3、再退 `SetProcessDPIAware`，并打印 DPI_AWARE 自证。
2. **PrintWindow 抓不到弹窗/菜单**：改用屏幕 BitBlt（`0x00CC0020`）＋`WindowFromPoint`/`GetAncestor` 属主闸门；打印 `TOP_PID==EXPECT_PID`。
3. **置顶必须真实**：SetForegroundWindow 会被抢 ⇒ AttachThreadInput＋BringWindowToTop＋真实点击兜底（Ensure-Top）。
4. **跨进程伪造 WM_RBUTTONDOWN/UP 不触发 NM_RCLICK**：右键菜单必须真实鼠标输入。
5. **ComboLBox 的 GW_OWNER 不是 combo 控件**：按几何 gap≈0 匹配＋按 PID 过滤类名 '#32768'，且只抓下拉矩形。
6. **mcode-tools args 文件路径写错会静默沿用旧日志**：每次必须打印 LOG_HEAD 校验（VISION_EXIT=0 也可能是旧内容）。
7. **PowerShell 数组字面量**：`@($a.Width-3,$b.Height-3)` 会被解析成 op_Subtraction 报错 ⇒ 必须写 `@(($w-3),($h-3))`。
8. **Add-Type 类内重复声明同名 P/Invoke 会编译失败**：每个 P/Invoke 单独类或复用已声明类型。
9. **bash 硬安全政策**：`Set-Location` 后跟写/删目标 ⇒ 整条命令被拒；可行形状＝全程绝对路径＋无 Set-Location。工作区内 `Copy-Item -Recurse`／`Remove-Item -Recurse` 在命令层被拒 ⇒ 夹具重置用单文件 `Copy-Item -LiteralPath X -Destination Y -Force`。
10. **验收脚本不能并发跑**（坑35）；日志落盘用 `pwsh -File script *> log`（Tee-Object 抓不到 Write-Host）。
11. **harness exit 0 ≠ 全绿**：必须回读判定行；真红判据＝`  FAIL %s:%d` 行或 failed 计数非 0。`Select-String 'FAIL'` 大小写不敏感会命中名字含 failure/fails 的 [ OK ] 行。
12. **exe 哈希必须变化**否则视为陈旧构建（Copy-Item 旧 mtime 会骗过 MSBuild）。
13. **M2 已验证修复本体禁止回归**（字节级不动）；验收判据表达式不得放宽。
14. **台账在 `.superpowers\sdd\.gitignore:1:*` 命中范围内** ⇒ 不进提交；用 `git check-ignore -v` 复核，不要盲目 `git add`。
15. 台账文件编码＝BOM ＋ 纯 LF（CR=0）；`.cpp/.h`＝BOM+LF；`tools\*.ps1`＝BOM+LF+无尾换行；纯 ASCII 脚本（`build\m3-t8-capture2.ps1`、`build\run-m3-t7-accept.ps1`、`build\m3-t8-capture.ps1`）无 BOM。
16. **本模型无图像输入**：像素目检走 mcode-tools 多模态（先 load `mcode-tools-master` skill）或本地像素统计（ASCII 色图），不要 `read` PNG。
17. **抓屏取证前确认 Default 桌面**（影刀虚拟桌面禁用）：`GetThreadDesktop`＋`GetUserObjectInformationW` 取桌面名；取帧优先 `PrintWindow(hwnd,hdc,2)`，本轮为对齐屏幕坐标空间改用屏幕 BitBlt。
18. **共享路径 `E:\Users\Duanyi\.minimax\.minimax\maintenance\task-state\LATEST.md` 属别项目（PractiLog），禁止读取**；进度只认本仓库 docs/ 与 `.superpowers\sdd\`。

---

## 8. 下阶段计划（建议，按优先级）

1. **用户亲手目检 v2 截图**（`reports\m3\m3-main-v2.png`、`m3-edit-card-v2.png`、`m3-settings-card-v2.png`、`m3-context-menu-v2.png`、`m3-settings-dropdown3101-v2.png`、`m3-settings-dropdown3102-v2.png`）并给主观反馈；观感类诉求一律走新一轮「改产品 → 门禁 → 复验收 → 重新取证」，不得直接改源不重跑门禁。
2. 若要继续提纯苹果风：可评估搜索框图标/文字间距微调（当前间隙≈2 px）、下拉列表自绘化（替换 CBS_DROPDOWNLIST）、卡片阴影。三项都会触碰 src ⇒ 必须重跑门禁与 Task 7 验收。
3. 功能向待办（计划已留预留 ID，本轮未实现）：导入导出（预留 ID）、层级分类扩展、Alt+Up/Down 键盘排序（代码已有 Alt+Up/Down 相关分支的留口）。
4. 多 DPI／多显示器适配验证（当前只在 175%／3840×2160 单屏验证过）。
5. 如需发布：仓库无远端，发布/push/tag 必须先取得用户当轮明确授权。

---

## 9. 收口事实

- 收口提交：**单条本地 commit**，含 13 个设计文件＋M3 计划＋11 个已改源码/测试文件＋3 个新源文件（`UiTheme.h`、`SettingsDialog.h`、`SettingsDialog.cpp`）＋v2 证据 PNG（7 个）＋两份证据 txt＋本 handoff 文档。
- **不含**：用户草稿《FluxPhrase-Development-Plan.md》；台账（gitignore 命中，提交后追加）；v1 作废截图（留盘不入库）。
- **不 push**（仓库无远端）。
- 本文件随该提交入库，故文内不写自身提交号；提交号以 `git -C F:\soft\00selfmade\fluxphrase log -1 --format=%H` 盘上回读为准（同步记入台账收口节）。
