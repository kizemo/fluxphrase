# M1 测试报告（Task 6 真机验收收口）

## 1. 运行环境
- 构建：Release|x64，MSVC v143，/MT 静态链接（本任务回读：`src/app/fluxphrase-app.vcxproj` PlatformToolset=v143 :23/:29，Release RuntimeLibrary=MultiThreaded :64，Debug=MultiThreadedDebug :45；src 下 5 个工程 app/config/logging/phrase-core/tray 同规）。
- 被测产物：`build/Release/FluxPhrase.exe`（门禁日志 `fluxphrase-app.vcxproj -> …\FluxPhrase.exe`，build/m1-task6-gate.log:6；本任务实测体积 539136 B）。
- 门禁命令：`pwsh -NoProfile -File tools\build-and-test.ps1`
- 验收命令：`pwsh -NoProfile -File tools\m1-acceptance.ps1`（6 步，每步 [PASS]/[FAIL] + 原始证据，末尾汇总，退出码反映全过与否）
- VS 实例（本任务 `vswhere -all -prerelease -products *` 回读）：`C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools` installationVersion=18.7.11919.86（Visual Studio 生成工具 2026）；并排 `…\2022\BuildTools` installationVersion=17.14.37328.6（生成工具 2022）。v143 工具集由并排 VS2022 BuildTools 提供，MSBuild 自动解析（沿用 M0-report.md §1 口径；`vswhere -latest` 不带 -prerelease 时返回空，故本任务用 -all -prerelease 重查）。
- 主机：OS 10.0.26300.0，pwsh 7.7.0，win32 x64。
- 桌面：验收脚本 P/Invoke `GetThreadDesktop`+`GetUserObjectInformationW` 回读 DESKTOP=Default（build/m1-acceptance.log:12），非影刀虚拟桌面；未取像素截图（程序化证据为主，brief 允许）。
- 真实数据边界：只读写 `%APPDATA%\FluxPhrase\config.yaml`（实测 `C:\Users\Duanyi\AppData\Roaming\FluxPhrase\config.yaml`，89 B）与 `%LOCALAPPDATA%\FluxPhrase\logs\fluxphrase.log`；绝不读写 `%APPDATA%\Fluxing\phrases.yaml`。

## 2. 测试计数（抄最终运行末行 `== N tests, M failed ==`）
- N = 53，M = 0（实测末行 `== 53 tests, 0 failed ==`，build/m1-task6-gate.log:119；`APP: …\FluxPhrase.exe (exists=True)` :120；`EXITCODE=0` :121）。
- `EXITCODE=0` 由本轮 wrapper 追加（`tools\build-and-test.ps1` 本身不打印该行，只透传测试 exe 退出码；沿用 M0 评审 M-6 口径，避免把不存在的输出当证据）。
- 计数沿革：M0 收口 39（M0-report.md §2）→ Task 3 基线 47→51（+4 logging 用例，task-3-report.md §1）→ Task 4 +2 tray 用例 ⇒ 本轮 53。plan/brief 印的 51/49 为陈旧预期，以实际门禁末行为准，不改测试凑数。
- 新增 tray 两用例（build/m1-task6-gate.log:115-118）：`tray_second_acquire_fails_while_first_holds` [ OK ]、`tray_acquire_succeeds_after_release` [ OK ]。
- 性能门禁（search_perf，build/m1-task6-gate.log:101-102）：`search_all_ms=0.808 hits=5000`、`search_selective_ms=0.650 hits=1`，均 ≤50 达标（对应 v2 §8「搜索过滤响应 ≤50 ms @5,000 条」，M0 已提前验证，本轮复测仍达标）。
- 容忍度闸门：`TOLERANCE_VERDICT: SUPERSET_NOT_TOLERATED`（build/m1-task6-gate.log:113）。
- 顺序约束：互斥名 `Local\FluxPhrase.SingleInstance.v1` 与测试 exe 共用 ⇒ 先确认无 fluxphrase.exe 进程再跑门禁（本轮 PREFLIGHT_FLUXPROC=0），门禁绿后再启动验收脚本（先停 app → 跑测试 → 再启动 app）。

## 3. 资源预算实测（工作集 + exe 体积）
- **空闲常驻工作集**（v2 §8 标「硬验收，M5 实测」；本轮按 Task 6 brief step5 提前实测，类比 M0 提前验搜索性能）：托盘常驻 **真实 `Start-Sleep 600`（10 分钟，未缩短）** 后 `WorkingSet64 = 12021760 B = 11.465 MB` ≤ `20971520 B（20 MB）` ⇒ **达标**。
  - 等待前 WS_BEFORE=11833344 B（11.285 MB），600 s 后 WS_AFTER=12021760 B，增长 188416 B（≈184 KB / 0.180 MB），进程 ALIVE=True。
  - 证据：build/m1-acceptance.log:46-49（`STEP5_WS_BEFORE_BYTES=11833344`、`STEP5_ALIVE=True WS_BYTES=12021760 WS_MB=11.465 LIMIT_BYTES=20971520 EXE_BYTES=539136`、[PASS] STEP5）。
- **构建 exe 体积**：`build/Release/FluxPhrase.exe = 539136 B（≈0.514 MB）`（本任务 `Get-Item` 实测，与门禁/验收两处回读一致）。
  - 口径说明：v2 §8「分发包绿色 exe ≤10 MB / 安装包 ≤15 MB」属 **M6 打包范围**；本轮**不打包不发布**（NSIS/绿色包属 M6），只测构建产物 exe。539136 B 远低于 10 MB，但「构建 exe」与「分发包」口径不同，不冒充 M6 验收。
- 范围说明：v2 §8 其余指标（面板唤起峰值 ≤50 MB、热键→面板 ≤200 ms、长稳 24 h 增长 ≤5 MB）属 M5 实测（面板/热键属 M2+）；搜索过滤 ≤50 ms@5000 已在门禁 search_perf 验证（§2）。本轮提前验证项 = 空闲工作集 + 构建 exe 体积。

## 4. 托盘与单实例验收（6 项逐项证据）
原始证据：build/m1-acceptance.log（ASCII 标记 + \uXXXX 转义）与 build/m1-acceptance-evidence.log（原始 UTF-8 中文）。下列中文行抄自 evidence log。

1. **托盘常驻 [PASS]**：`STEP1_PID=221680 ALIVE=True PROCCOUNT=1 TRAY_NEEDLE=True`（log:16）。日志 delta（evidence:8-9）：
   ```
   2026-12-04 00:04:14.705 [ERROR] FluxPhrase 启动，单实例已获取
   2026-12-04 00:04:14.727 [ERROR] 托盘图标已注册
   ```
   `托盘图标已注册` 行仅在 `Shell_NotifyIcon` 返回 TRUE 时写（main.cpp:113）⇒ 托盘图标存在的程序化证据。
2. **二次启动不多开 [PASS]**：`STEP2_EXITED=True EXITCODE=0 PROCCOUNT=1 FIRST_ALIVE=True SECOND_NEEDLE=True`（log:20）。delta（evidence:11）：
   ```
   2026-12-04 00:04:14.967 [ERROR] 检测到已有实例，静默退出（退出码 0）；已有实例在运行：命名互斥体已存在（ERROR_ALREADY_EXISTS）（错误码 183）
   ```
   互斥名 `Local\FluxPhrase.SingleInstance.v1`；第二实例退出码 0、首实例仍存活、进程计数仍 1。
3. **改配置重启生效 [PASS]**（反向对照 info=True / error=False，log:31）：
   - 停首实例（error）：`00:04:14.995 [ERROR] FluxPhrase 退出`，CODE=0（evidence:13）。
   - config→info 重启：`00:04:15.051 [INFO] FluxPhrase 启动，单实例已获取` + `00:04:15.074 [INFO] 托盘图标已注册`，INFO_PRESENT=True（evidence:15-16）；停 info：`00:04:15.245 [INFO] FluxPhrase 退出`（evidence:18）。
   - config→error 重启：`00:04:15.296 [ERROR] …启动` + `00:04:15.319 [ERROR] 托盘图标已注册`，INFO_PRESENT=False（evidence:20-21）⇒ INFO 行不再出现（鉴别力）。
4. **日志按级别输出 [PASS]**（四级全扫，log:39-44）：`ERROR own=9 foreign=0 / INFO own=3 foreign=0 / DEBUG own=3 foreign=0 / WARN own=3 foreign=0`（foreign=0 ⇒ 无低于配置级别的杂散标签）。
   - debug：`00:04:15.556/.579 [DEBUG]` 启动/托盘 + 停 `.754 [DEBUG] FluxPhrase 退出`（evidence:25-28）。
   - warn：`00:04:15.801/.822 [WARN]` + 停 `00:04:16.002 [WARN] …退出`（evidence:30-33）。
   - final error（常驻供 step5/6）：`00:04:16.047/.068 [ERROR]`（evidence:35-36）。
5. **空闲工作集 ≤20 MB [PASS]**：见 §3（12021760 B ≤ 20971520 B，真实 600 s 等待）。log:47-49。
6. **退出路径 [PASS]**：`STEP6_HWND_NONZERO=True POST=True EXITED=True EXITCODE=0 EXIT_NEEDLE=True`（log:51）。向隐藏窗口（类 `FluxPhraseTrayHost`、标题 `FluxPhrase`）`PostMessage(WM_CLOSE)` ⇒ DestroyWindow ⇒ WM_DESTROY ⇒ PostQuitMessage(0)；delta（evidence:40）：
   ```
   2026-12-04 00:14:16.321 [ERROR] FluxPhrase 退出
   ```
- **汇总**（log:57-68）：STEP1–6 全 PASS，`RESIDUAL_PROC=0`，`CONFIG_RESTORE_MATCH=True`，`ACCEPTANCE_ALL_PASS=True`，`ACCEPTANCE_RESULT=PASS`，`EXITCODE=0`；wrapper `ACCEPTANCE_EXIT=0`。
- 结束后独立回读（00:14:29）：FLUXPROC=0（无残留进程）、config SHA256 == 原值（见 §5）、exe=539136 B。
- 抓屏：未取像素证据（brief 允许，程序化证据为主）；桌面=Default 已确认，未进影刀虚拟桌面，未破坏性重启 Explorer。

## 5. 日志与配置验收（级别对照表）
配置 `log_level` → 启动/托盘/退出行的级别标签（**重启生效**，抄自 evidence log 实测行）：

| config log_level | 启动行标签 | 托盘行标签 | 退出行标签 | INFO 行出现 |
|---|---|---|---|---|
| error | [ERROR] | [ERROR] | [ERROR] | 否（STEP3B INFO_PRESENT=False） |
| info | [INFO] | [INFO] | [INFO] | 是（STEP3A INFO_PRESENT=True） |
| debug | [DEBUG] | [DEBUG] | [DEBUG] | 四级全扫 own=3 foreign=0 |
| warn | [WARN] | [WARN] | [WARN] | 四级全扫 own=3 foreign=0 |

- **关键区分（不冒充）**：app 发射点 main.cpp:105/113/115 按配置级别写（`logger.Write(level,…)`），:79/:110 固定 kError。app **无任何低于配置级别的发射点** ⇒ 真机 INFO↔ERROR 对照证明的是「配置→级别标签映射 + 重启生效」，**不是**「过滤丢弃」。
- **过滤丢弃**（Logging.cpp:227 `if (level < min_level_) return;`）由单测 `logging_filters_below_min_level` + Task 3 mut1 变异（过滤恒接受 ⇒ 该测试红 7 checks）证明（见 §6），不以真机标签缺席冒充。低于配置级别的标签缺席 ≠ 过滤证明（emission inventory，log:43 / evidence:38）。
- 日志格式：UTF-8 **无 BOM**（`LOG_UTF8_NO_BOM=True`，log:14），追加模式，行格式 `YYYY-MM-DD HH:MM:SS.mmm [LEVEL] message`（本地时间、毫秒补零 3 位、级别名大写）。日志基线长 2053 B（log:13），验收后 3279 B（独立回读），新增段按字节偏移 delta 读取。
- **config 边界与恢复证明**：原字节 89 B，SHA256=`4339627235D6F268346EFC596194AAC97F63E1952425E306E4796ED718320CF7`（内容 `version: 1 / log_level: error / hotkey: Alt+. / inject_mode: clipboard / panel_x: -1 / panel_y: -1`，全 ASCII，LF）。验收前备份原字节到 build/ 下 gitignored 文件（`CONFIG_BACKUP_MATCH=True`，log:10）；STEP3/4 的 config 改写均从原始快照派生；finally 恢复原字节并回读 `CONFIG_RESTORED_SHA256=4339627235…`、`CONFIG_RESTORE_MATCH=True`（log:54-56）。结束后独立 `Get-FileHash` 复核 == 原值（CFG_MATCH_ORIG=True）。全程未碰 `%APPDATA%\Fluxing\phrases.yaml`，未删除工作区外任何文件。

## 6. 判别力证明（变异红跑 + 本轮配置反向对照）
- **更正 brief 误标**：brief Step 3 §6 写「Task 0 变异红跑」是误标——Task 0 是 M0 `model_save_flush` 修复波，与 logging 无关。M1 logging 的真实变异证据是 **Task 3 mut1（过滤）+ mut2（滚动）**，引 build/task3-mut1-red.log / build/task3-mut2-red.log（本任务回读确认在盘），变异过程见 task-3-report.md §6。
- **mut1 级别过滤恒接受**：`Logging.cpp` 写前判断由 `if (level < min_level_) return;` 改为 `if (level < Level::kDebug) return;`（kDebug 是最小值 ⇒ 恒不成立 ⇒ 任何级别都写）。结果 `logging_filters_below_min_level` FAIL **7 checks**（test_logging.cpp:116/117/118/124/125/126/127：min=error 时 debug/info/warn 消息与标签仍落盘），末行 `== 51 tests, 1 failed ==`（task3-mut1-red.log:121；FAIL 7 checks 见 :62-69），退出码 1（task-3-report.md §6.1 实测；red log 末行即测试汇总，本身不含 EXITCODE 行）。其余 50 用例保持绿 ⇒ 归因干净。
- **mut2 关闭滚动**：`Logging.cpp` 写前判断由 `… > max_bytes_)` 改为 `… > max_bytes_ * 1000u)`（阈值放大 1000 倍 ⇒ 测试用 128 字节上限不再触发轮转）。结果 `logging_rotates_when_exceeding_max_bytes` FAIL **6 checks**（test_logging.cpp:211/212/214/218/219/220：`.1`/`.2` 备份不存在、当前文件超 max_bytes、备份内容为空），末行 `== 51 tests, 1 failed ==`（task3-mut2-red.log:120；FAIL 6 checks 见 :66-72），退出码 1（task-3-report.md §6.2 实测；red log 本身不含 EXITCODE 行）。
- **还原**：精确反向编辑（非 git checkout，避免 autocrlf smudge 破坏字节口径），SHA-256=`E1E36E288FA24545DD79CFF2BAE2DECD206CC6E38E472641787A6166059AEDEB` 与变异前一致，`git diff` 空，门禁复绿 `== 51 tests, 0 failed ==`（task3-restore-green.log，task-3-report.md §6.3）。注：变异跑时 N=51（tray 2 用例 Task 4 才加，现门禁 53）。
- **本轮真机第二判别力证据**：STEP3 配置反向对照（info ⇒ INFO_PRESENT=True；error ⇒ INFO_PRESENT=False，log:26/29/31），证明配置确实驱动级别标签且重启生效，非恒真断言。

## 7. 验收清单（对照 v2 §7 M1 验收逐项勾选，docs/fluxphrase-development-plan-v2.md:230-232）
- [x] **托盘图标/菜单（常驻托盘）**——STEP1 `托盘图标已注册`（Shell_NotifyIcon TRUE）+ 进程常驻 10 分钟（§4-1/§3）；菜单渲染属真机视觉，未取像素证据（见 §8）。
- [x] **互斥体单实例（二次启动不多开）**——STEP2 退出码 0 + PROCCOUNT=1 + `检测到已有实例` 行（§4-2）；单测 `tray_second_acquire_fails_while_first_holds` / `tray_acquire_succeeds_after_release`（gate:115-118）。
- [x] **config.yaml 读写（改配置重启生效）**——STEP3 info↔error 反向对照（§4-3/§5）；config 字段往返由单测 config_roundtrip_preserves_fields 等覆盖（gate:10-11）。
- [x] **日志框架（滚动、级别；日志按级别输出）**——STEP4 四级对照（§4-4/§5）+ §6 mut1/mut2 判别力；滚动单测 logging_rotates_when_exceeding_max_bytes（gate 绿）。
- 资源预算（v2 §8）：空闲工作集 ≤20 MB 本轮提前实测达标（§3）；其余 §8 指标属 M5/M6 实测范围（见 §8）。

## 8. 阻塞与待验证
- **无阻塞**。门禁 EXITCODE=0（build/m1-task6-gate.log:121），验收 6 步全 PASS、ACCEPTANCE_RESULT=PASS、ACCEPTANCE_EXIT=0；config 原字节恢复 SHA 一致，无残留进程。
- **待验证（Task 5 审查 §6 NOT VERIFIED 边界带入）**：
  1. 真机视觉/托盘菜单渲染：未取像素证据（程序化证据为主，brief 允许）；托盘图标存在以 Shell_NotifyIcon TRUE + 日志行为准，菜单项渲染未截图核对。
  2. `--help` 运行期实际输出文本：`WriteConsoleW` 写父控制台屏幕缓冲，重定向管道捕获不到；kUsage（main.cpp:18-27）已代码审查，退出码 0 + 零副作用 + 绕过单实例已验证（Task 5），运行期文本未逐字捕获。
  3. Explorer 重启 `TaskbarCreated` 重加：禁破坏性重启 Explorer，无自动化用例；TrayHost.cpp:90-100 已审查未触发。
  4. `TrayHost.Start` 失败 return 3 防御路径：main.cpp:107-112 已审查未强制触发。
  5. 面板唤起峰值 ≤50 MB、热键→面板 ≤200 ms、长稳 24 h 增长 ≤5 MB：属 M5 实测（面板/热键属 M2+，本轮无面板）。
  6. 分发包绿色 exe ≤10 MB / 安装包 ≤15 MB / 零第三方运行时：属 M6 打包范围（本轮只测构建 exe 539136 B，未打包不发布）。
- **范围说明**：v2 §8 资源与性能预算标「硬验收，M5 实测」；本轮按 Task 6 brief 提前实测空闲工作集 + 构建 exe 体积（类比 M0 提前验搜索性能），其余指标不在本报告覆盖。
