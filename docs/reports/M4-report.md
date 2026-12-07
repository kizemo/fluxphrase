# M4 测试报告（文本上屏加固 + 界面两项改动）

## 1. 运行环境

- 构建：Release|x64，MSVC v143，/MT 静态链接（沿用 M1-report.md §1 口径）。门禁命令：`pwsh -NoProfile -File tools\build-and-test.ps1 -Configuration Release`（本轮 `EXITCODE=0` 由 wrapper 追加，脚本本身只透传测试 exe 退出码）。
- 被测产物：
  - `build\Release\text-sender-tests.exe`——既跑单测，也当**真实注入探针**（`--inject <文本> --mode clipboard|sendinput`、`--probe`），对当前前台窗口真实上屏一次。
  - `build\Release\FluxPhrase.exe`——界面两项改动的像素实测对象。
- 主机：OS 10.0.26300.0，pwsh 7.7.0，win32 x64。
- 桌面：像素脚本先 `SetProcessDpiAwarenessContext(-4)` 再 `GetDpiForWindow` 推算 scale，取帧用 `PrintWindow(hwnd,hdc,2)`；**未进影刀虚拟桌面**（本机影刀 RPA 会开虚拟桌面，在那上面取帧得到的不是真实画面）。
- 真实数据边界：兼容矩阵全部使用**自造夹具**（临时目录里的 html / txt / bat / ps1）与自造剪贴板内容；不读写用户真实数据，不触碰 `rime_claude` 仓库（只读）；矩阵跑完把用户剪贴板还原（文本类，实测 `INFO user clipboard restored (text)`）。
- 本模型不能读图：PNG 无法目检，界面结论一律来自**脚本像素断言 + 数据加载判据 + 哈希核对**。

## 2. 测试计数（盘上回读 `reports\m4-build-13.log`）

- 末行两段：`== 129 tests, 0 failed ==`（既有 phrase-core 等工程）与 `== 31 tests, 0 failed ==`（本轮新增的 text-sender 工程），`EXITCODE=0`。
- text-sender 单测计数沿革：20 → 25（剪贴板分类 / 通道决策 / 提权分支）→ **31**（本轮提权判定新增 6 个，见 §4.2）。不靠改测试凑数，计数以门禁末行为准。
- 命名规范自检（plan §12.1：只约束**文件名/目录名**与 **commit message** 纯 ASCII，文档与代码正文可用中文）：
  - `git -c core.quotepath=false ls-files | Where-Object { $_ -match '[^\x00-\x7F]' }` ⇒ 空
  - `git log --format='%s' | Where-Object { $_ -match '[^\x00-\x7F]' }` ⇒ 空

## 3. 界面两项改动（像素判据 + 判别力证明）

改动内容（`src\app\src\ManagerWindow.cpp` / `ManagerWindow.h:67`）：
1. 搜索框文字**垂直居中 + 增加左侧文字边距**：搜索框改为多行 EDIT（`WS_CHILD|WS_VISIBLE|WS_TABSTOP|ES_MULTILINE`，去掉 `ES_AUTOHSCROLL`）；`UpdateSearchTextMetrics()` 用排版矩形（`left = Scale(34, dpi_)`、`top = (height - tm.tmHeight)/2`、`right = width + 2048`，`EM_SETRECT` 的 **wParam 必须传 0**）；回车由 `SearchSubclassProc` 拦截（改为「进列表」），`OnSearchChanged()` 过滤 `\r`/`\n`。
   - 方案依据：`EM_SETRECT` 只被多行编辑框处理（微软文档 + 本机对照实验双重证实）；`EM_SETMARGINS` 在单行 EDIT 上读回垃圾值，故弃用，改用排版矩形控制左边距。
2. 选中（激活）可上屏的短语行加**浅蓝高亮背景**：`DrawListItem` 用 `kAccentSoft = RGB(230,240,254)` 画选中行底。

判据与结果（脚本 `tools\m4-ui-verify.ps1`，日志 `reports\m4-ui-verify-run6.log`、报告 `reports\m4\ui-verify-20261207-170434.txt`）：

| 判据 | 结果 | 说明 |
|---|---|---|
| C1-vertical-center | **PASS** | 文字墨迹中心 Y 与控件中心差 `delta=1.0px`（容差 5.2） |
| C2-left-margin | **PASS** | 墨迹左边界 `ink left = 62px`（需 ≥ 52.5） |
| C3-row-highlight | **PASS** | 高亮色覆盖选中行 `96.7%` 像素 |
| NC1-vertical-criterion-discriminates | **PASS（判红）** | 坏样本 `delta=12.0px` > 阈值 7.9 ⇒ 判据能把「没居中」判红 |
| NC1b-restore-returns-to-green | **PASS** | 还原后 `delta=1.0px` |
| NC2-left-criterion-discriminates | **PASS（判红）** | 坏样本 `ink left = 2px` < 52.5 |
| NC2b-restore-keeps-left-margin | **PASS** | 还原后 `ink left = 62px` |
| NC3-highlight-moves-to-new-row | **PASS（判红）** | 新选中行必须带高亮，坏样本 `0.0%` < 5% |
| NC3b-unselected-row-has-no-highlight | **PASS** | 未选中行高亮占比 `0.0%` |

末行 `ALL CHECKS PASSED`。**每个判据都有配套坏样本并实测判红**（0 命中不当作生效）。

## 4. 本轮修的两个真实产品缺陷

### 4.1 提权降级路径会覆盖用户的非文本剪贴板

- 违反项：plan §9 风险 R5「还原不了 ⇒ 绝不碰用户剪贴板」。原实现在「目标是提权窗口」分支里，先把文本写进剪贴板（等待用户手动 Ctrl+V），但目标剪贴板里若有图片/文件/HTML 这类**还原不回来的格式**，用户的原内容就被永久覆盖。
- 修法（`src\text-sender\include\fluxtextsender\TextSenderCore.h` / `src\text-sender\src\TextSenderCore.cpp` / `src\text-sender\src\TextSender.cpp` / `src\app\src\TextSender.cpp` / `src\config\include\fluxconfig\I18n.h`）：
  - `DegradeReason` 新增 `kTargetElevatedNonTextClipboard`、`kTargetElevatedClipboardBusy`；`DegradeReasonName` 增 `target_elevated_non_text_clipboard`、`target_elevated_clipboard_busy`。
  - `PlanInjection()` 提权分支：剪贴板打不开 ⇒ `kTargetElevatedClipboardBusy`；剪贴板是 `kTextWithOther` / `kNonTextOnly` ⇒ `kTargetElevatedNonTextClipboard` **直接返回，不写剪贴板**（宁可拒绝上屏，也不毁用户剪贴板）。
  - app 层 `MessageFor()` 增两条中文提示；`I18n.h` 补齐 M4 相关中→英对照（已 grep 确认 11 条齐全）。
- 单测新增 5 个：`elevated_non_text_clipboard_rejected`、`elevated_non_text_only_rejected`、`elevated_clipboard_busy_rejected`、`elevated_good_vs_bad_clipboard_differ`、`degrade_reason_names`。

### 4.2 提权判定误判（关键缺陷，已端到端验证）

- 根因：`ProbeForegroundTarget()` 的主判定得出「与目标同级」后，**兜底分支又用写死的 Medium(0x2000) 重新比了一遍**。本机所有程序都以管理员身份运行（VS Code 标题带 `[Administrator]`、终端标题带「管理员:」，`S-1-16-12288` = High 0x3000），于是**同级**目标被误判成「提权窗口」⇒ 降级为 `kClipboardManual`（逐字输入被 UIPI 拦掉）⇒ 兼容矩阵全线 `inject-failed`。
- 修法：
  - 新增纯函数 `bool IsElevatedTarget(uint32_t our_rid, bool our_rid_known, uint32_t their_rid, bool their_rid_known, uint32_t medium_rid = 0x2000)`：目标级别读不到 ⇒ 保守判提权；本进程级别读不到 ⇒ 用 Medium 基准；否则 `their_rid > our_rid`。
  - `ProbeForegroundTarget()` 改为：以**本进程真实完整性级别**为基准，用 `OpenProcess(PROCESS_QUERY_INFORMATION)` 打开目标（被更高完整性级别挡住 ⇒ `ERROR_ACCESS_DENIED` ⇒ 判提权），拿到句柄后读目标 RID 交给 `IsElevatedTarget` 比较，**删掉写死 Medium 的兜底分支**。
- 单测新增 6 个（同级不算提权＝回归用例、高一级算提权、低一级不算、目标级别未知⇒保守、本进程级别未知⇒Medium 基准、好/坏样本鉴别力负控）。
- 端到端验证（`reports\m4\focus-probe.ps1`，对真实前台窗口跑注入器并读回其原始输出）：
  - 修复前：`RESULT ok=1 channel=clipboard-manual degraded=1 manual=1 reason=target_elevated`
  - 修复后：`RESULT ok=1 channel=sendinput degraded=0 manual=0 reason=none` 与 `RESULT ok=1 channel=clipboard degraded=0 manual=0 reason=none`（class=Notepad）⇒ 真正上屏，不再误降级。

### 4.3 粘贴通道的「还原剪贴板」与目标应用消费粘贴竞争 ⇒ 粘到用户原来的剪贴板内容（关键缺陷）

- 现象（兼容矩阵实测复现）：`word / clipboard` 判红，读回原文是 `read='M4PRE6325M4MARK6382M4FIXTURE'`——文档里粘进去的是**注入之前**剪贴板里的内容（矩阵预置的哨兵 `M4PRE####`），不是本轮短语 marker。
- 根因：粘贴通道在 `SendCtrlV()` 之后只等 `kPasteConsumeDelayMs = 200ms` 就 `RestoreClipboard()`。**按键送达 ≠ 目标应用已经读取剪贴板**：Office 消费粘贴明显更慢（还要初始化粘贴格式），等我们把剪贴板还原回旧内容之后，Word 才去读 ⇒ 粘上去的是用户原来的剪贴板。raw 行却是 `ok=1 channel=clipboard degraded=0 reason=none`（产品自认为成功），属于**静默输出错内容**，比「没粘上」更糟。
- 修法（`src\text-sender\src\TextSender.cpp`）：
  - 粘贴通道**不再就地还原**，改为延后 `kDeferredRestoreDelayMs = 1500ms` 由后台线程还原（`ScheduleDeferredClipboardRestore()`）；
  - 还原前先确认剪贴板里仍是**我们写进去的那段文字**（`ClipboardHoldsText()`）；若用户在这期间复制了新内容 ⇒ **不还原**，绝不毁掉用户刚复制的东西；
  - pending 状态加锁（`std::mutex g_pending_mutex`），注入线程与延后还原线程并发安全；
  - 手动粘贴通道（提权窗口）语义不变：仍靠「下次注入 / 进程退出」还原，不加定时器（用户可能过一会儿才按 Ctrl+V）；
  - 探针 `text-sender-tests.exe --inject` 在剪贴板通道后等 2s 再退出，保证延后还原在进程结束前完成。
- 验证（同一夹具、同一读回口径）：修复前 `read='M4PRE6325M4MARK6382M4FIXTURE'`（含哨兵、不含本轮 marker）⇒ FAIL；修复后 `read='M4MARK9481M4MARK1028M4FIXTURE'`（本轮 marker 在最前、哨兵不在）⇒ PASS（`reports\m4-compat-matrix-office5.log` 对比 `reports\m4-compat-matrix-office6.log`）。
- 残留风险（如实记录，不当成已解决）：目标应用若在 1.5s 之后才读剪贴板，仍可能读到还原后的内容；且「延后还原」窗口内剪贴板里暂存的是短语而非用户原内容。要彻底消除需要「确认目标已消费」的可观测机制（Windows 无通用 API），或改用延迟渲染（delayed rendering）并长期持有剪贴板所有权 —— 属后续可选优化。

### 4.4 兼容矩阵 harness 自身的缺陷（工具侧，非产品缺陷，但必须记录）

本轮矩阵从「11 个失败」收敛到全绿过程中，定位并修掉的是**测量工具**的缺陷，不是产品缺陷。若不记录，会被误读成产品修好了：

1. **`INPUT` 结构体尺寸错误 ⇒ 所有组合键静默失效**：脚本里的 C# `INPUTUNION` 只声明了 `KEYBDINPUT`（24 字节）⇒ `INPUT` 只有 32 字节，而 x64 `SendInput` 要求 `cbSize=40`，内核直接判 `ERROR_INVALID_PARAMETER`，**一个键都发不出去**。表现：注入器（另一个 C++ 实现）打字正常，但矩阵自己的 Ctrl+A / Ctrl+C / Enter 全部无效 ⇒ notepad/vscode/word/excel 读回的还是用户原剪贴板（len=20），cmd/powershell 收不到完整行（文件读回 len=0）。修法：`INPUTUNION` 补到 32 字节（`[FieldOffset(24)] private long _pad;`），并在日志打印 `INFO SendInput struct size = 40 (must be 40 on x64)` 作为常驻自检。
2. **夹具名跨运行不唯一 ⇒ 残留窗口冒充本轮目标**：老运行残留的 `m4host.html` 窗口与本轮目标同名，`Wait-Window` 选中的是残留窗口（标题停在文件名、页面没加载）⇒ chrome 用例焦点判错、读回判错。修法：夹具**文件名与页面标题都带运行 tag**（`m4host<tag>.html` / 标题 `m4host<tag>`），本轮目标不可能与任何残留窗口同名。
3. **Office 首次运行对话框/启动画面抢前台**：Word 首次运行弹 `NUIDialog`、Excel 弹 `MsoSplash`，注入内容落进了对话框而不是文档。修法：按**窗口类名**选文档窗口（Word=`OpusApp`、Excel=`XLMAIN`——**不是 `EXCEL7`**，本机不存在该类），并在每个用例前 `Dismiss-OfficePopups` 关掉 `NUIDialog`/`MsoSplash`/`MsoCommandBar`/`bosa_sdm_*`/`#32770`。
4. **键码写错 ⇒ 自己打开了 Office 的模态对话框**：`Ctrl+Home` 的虚拟键码是 `VK_HOME(0x24)`，脚本里写成了 `0x48`（字母 **H**）⇒ Word 打开「查找和替换」对话框、Excel 打开「定位」对话框，两个对话框都是模态的，直接抢走前台（症状：前台在注入期间丢失，判据只能记 SKIP）。修法：改用 `0x24`；Excel 侧改用 `Ctrl+Home`（跳到 A1）而不是 `Ctrl+G`（会弹「定位」对话框）。
5. **残留 Office 进程阻塞本轮**：Office 会复用已运行的实例，且上一轮的模态对话框会留在那个进程里 ⇒ 本轮文档打不开、按键被吞。修法：`Cleanup-Office()` 在矩阵启动前关掉并杀掉「所有可见窗口都属于本项目夹具」的 WINWORD/EXCEL 进程（有非本项目窗口则跳过并记录，绝不碰用户文档）。
6. **控制台读回**：本机 cmd/powershell 由 Windows Terminal(ConPTY) 承载，没有传统控制台屏幕缓冲区可读 ⇒ 改为「应用自己把收到的行写进文件」（cmd 用 bat 的 `set /p` 循环、powershell 用 `Read-Host` 循环），矩阵在注入后补发 Enter。
7. **读回原文必须打出来**：只有 `good=False` 无法区分「产品没送到」与「测量方法错了」；矩阵现在把读回原文（截断 120 字符、转可打印 ASCII）写进每条用例的 note。正是这条原文定位出了 §4.3 的真实缺陷。
8. 附带：控制台读回改为「应用自己把收到的行写进文件」（cmd 用 bat 的 `set /p` 循环、powershell 用 `Read-Host` 循环），矩阵在注入后补发 Enter；本机 cmd/powershell 由 **Windows Terminal(ConPTY)** 承载，没有传统控制台屏幕缓冲区可读（`AttachConsole` 成功但 `CONOUT$` 读不到、`GetConsoleScreenBufferInfo` 返回 size=0x0）。

## 5. 兼容矩阵实测（本次最终跑）

- 脚本：`tools\m4-compat-matrix.ps1`（不加 `-Only` = 全量 8 个目标 + 3 条附加判据）。
- 日志：`reports\m4-compat-matrix-final.log`；矩阵报告（盘上回读）：`reports\m4\compat-matrix-20261207-181052.txt`。
- 退出码 `0`，报告末行 `failed cases: 0`。

### 5.1 自动用例（19 条全 PASS）

| 目标 | 通道 | 结果 | 读回原文（判据证据） |
|---|---|---|---|
| notepad | sendinput | PASS | `M4MARK3563` |
| notepad | clipboard | PASS | `M4MARK3563M4MARK8842` |
| chrome | sendinput | PASS | `m4host298362\|M4MARK8686` |
| chrome | clipboard | PASS | `m4host298362\|M4MARK8686M4MARK4396` |
| edge | sendinput | PASS | `m4hostedge298362\|M4MARK1080` |
| edge | clipboard | PASS | `m4hostedge298362\|M4MARK1080M4MARK6890` |
| cmd | sendinput | PASS | `M4MARK6478\r\n` |
| cmd | clipboard | PASS | `M4MARK6478\r\nM4MARK6068\r\n` |
| powershell | sendinput | PASS | `M4MARK1338\r\n` |
| powershell | clipboard | PASS | `M4MARK1338\r\nM4MARK7837\r\n` |
| vscode | sendinput | PASS | `M4MARK9216` |
| vscode | clipboard | PASS | `M4MARK9216M4MARK2153` |
| word | sendinput | PASS | `M4MARK9993M4FIXTURE` |
| word | clipboard | PASS | `M4MARK8292M4MARK9993M4FIXTURE` |
| excel | sendinput | PASS | `M4MARK4905\r\n` |
| excel | clipboard | PASS | `M4MARK3351\r\n` |
| notepad | sendinput-cjk | PASS | 中文 marker 命中（`found=True`） |
| clipboard | restore | PASS | 剪贴板通道发送后回到 `M4ORIGINAL2472` |
| clipboard | non-text-degrade | PASS | `kindBefore=files kindAfter=files degraded=True` |

- 每条用例都同时跑**好样本**（必须找到本轮 marker）与**坏样本**（从未注入的 `M4NEVER####` 必须找不到）：19 条全部 `good=True bad=False`。**0 命中不当作生效**。
- raw 行全部 `channel=sendinput` / `channel=clipboard` 且 `degraded=0 reason=none` ⇒ 两条通道都真的压到了目标（不是被降级兜底蒙混过去）。
- 读回方式：浏览器读 `document.title`（夹具页面把 textarea 内容回显到标题）；记事本 / VS Code / Word 走 `Ctrl+A`+`Ctrl+C` 读剪贴板；Excel 走 `Ctrl+Home`（定位 A1）+ `Ctrl+C`；cmd / powershell 由应用自己把收到的行写进文件（矩阵在注入后补发 Enter）。

### 5.2 这套判据能判红（鉴别力证明）

- 同一套判据在 §4.3 修好之前，`word / clipboard` 实测 `good=False bad=False` **判红**（读回原文 `read='M4PRE6325M4MARK6382M4FIXTURE'` 里没有本轮 marker），修复后转 PASS ⇒ 判据不是恒绿。
- 更早几轮矩阵里 `notepad / vscode / cmd / powershell` 也出现过 `inject-failed`、读回只有哨兵值的判红样本（`reports\m4-compat-matrix-run3.log`），说明「注入没发生」「复制没发生」「产品没送到」三种失败都能被这套判据区分出来。
- 界面两项改动的像素判据同样有负控（§3 的 NC1/NC1b/NC2/NC2b/NC3/NC3b）。

### 5.3 人工项（7 条，见 §6）

矩阵里记为 `MANUAL`，本机无法自动构造：微信 / QQ / TIM / windows-terminal / elevated-window / remote-desktop / game。

## 6. 需要人工的项（本机无法构造，已在矩阵里记为 MANUAL）

| 项 | 原因 |
|---|---|
| 微信 / QQ / TIM | 需要已登录账号，人工在真实聊天输入框里试一次 |
| Windows Terminal 本身 | 跑在 ConPTY 上，没有传统控制台缓冲区；控制台路径已由 cmd 用例覆盖（cmd 读回走文件） |
| 提权窗口 | 需要比本进程完整性级别更高的目标窗口；决策逻辑由 `test_elevated_target_higher_level_is_elevated`、`test_plan_elevated_target_manual_paste` 覆盖 |
| 远程桌面 | 需要活动的 RDP 会话；决策逻辑由 `test_plan_remote_session_flagged_but_allowed` 覆盖 |
| 游戏 | 原始输入（raw input）游戏不吃 SendInput，必须人工跑 |

## 7. 验收清单（对照 v2 §10 验收口径，`docs\fluxphrase-development-plan-v2.md` 第 297-308 行）

- [x] 剪贴板分类 / 通道决策 / 代理对 / 速率：纯逻辑模块 `src\text-sender` + 单测（31 例）覆盖。
- [x] 通道决策：粘贴通道与逐字输入通道在真实目标上分别跑通（raw 行 `channel=clipboard` / `channel=sendinput`）。
- [x] 前台探测 / 提权 / 安全桌面 / 远程桌面判定：单测 + 端到端探针（§4.2）。
- [x] 剪贴板快照与还原：矩阵 `clipboard restore` 用例实测 `restored=True`；非文本剪贴板实测「降级且不碰」。
- [x] 还原时序安全：矩阵实测目标应用粘到的是**短语本身**而不是上屏前的旧剪贴板内容（§4.3，修复前该项判红）。
- [x] 兼容矩阵：见 §5（哪些自动、哪些人工见 §6）。
- [x] 界面两项改动：见 §3（像素判据 + 坏样本判红）。
- [ ] 未做：打包 exe / 安装包 / 发布（本轮不发布、不打包，用户未授权；发布口径维持 v1.0.0）。

## 8. 阻塞与待验证

- **无阻塞**。
- **待验证 / 边界（如实记录）**：
  1. 微信 / QQ / TIM / Windows Terminal / 提权窗口 / 远程桌面 / 游戏：见 §6，本机无法自动构造。
  2. 界面结论来自脚本像素断言，不是人眼目检（本模型不能读图）；请用户真机看一眼最终观感。
  3. 矩阵的「clipboard 通道」用例在目标应用剪贴板里带额外格式时会被**设计内保守降级**为逐字输入（`reason=clipboard_non_text`，§4.4 之外的产品规则，对应 plan §9 R5）；矩阵已改为在 clipboard 用例前放纯文本，保证真正压到粘贴通道（raw 行 `channel=clipboard degraded=0`）。
  4. **§4.3 的残留风险**：延后还原窗口为 1.5s；目标应用若更晚才读剪贴板，仍可能读到还原后的内容（Windows 没有「确认目标已消费粘贴」的通用 API，彻底消除需要延迟渲染等进一步设计）。窗口期内剪贴板里暂存的是短语而不是用户原内容。
  5. 本轮未打包、未发布、未改动已安装版；`D:\Program Files\FluxPhrase\FluxPhrase.exe` 的用户实例在收口时**仍在运行**（pid 345840 / 347836，收口时实测在列，未被本轮改动）。
  6. `SendInput` 的 `INPUT` 尺寸是 harness 侧的坑（§4.4-1），产品侧 `src\text-sender\src\TextSender.cpp` 用的是自己的 C++ 实现，不受此影响。

## 9. 交接

- 交接文档：`docs\handoff-t28-m4-text-sender-2026-12-07.md`（ASCII 文件名，保持 untracked）。
- 本轮新增/修改的关键文件：
  - `src\text-sender\include\fluxtextsender\TextSenderCore.h`、`src\text-sender\src\TextSenderCore.cpp`（决策核心 + `IsElevatedTarget`）
  - `src\text-sender\src\TextSender.cpp`（Win32 运行时层 + §4.3 的延后还原）、`src\text-sender\include\fluxtextsender\TextSender.h`
  - `src\app\src\TextSender.h/.cpp`、`src\app\src\main.cpp`（app 接线）
  - `src\app\src\ManagerWindow.cpp`、`src\app\src\ManagerWindow.h`（界面两项改动）
  - `src\config\include\fluxconfig\I18n.h`（中→英对照补齐）
  - `test\test_text_sender.cpp`（31 例）、`test\text-sender-tests.vcxproj`、`src\text-sender\text-sender.vcxproj`
  - `tools\m4-ui-verify.ps1`、`tools\m4-compat-matrix.ps1`、`tools\m4-console-dump.ps1`
- 证据路径：`reports\m4-build-13.log`、`reports\m4-ui-verify-run6.log`、`reports\m4\ui-verify-20261207-170434.txt`、`reports\m4-compat-matrix-final.log`、`reports\m4-compat-matrix-office5.log`（§4.3 修复前）、`reports\m4-compat-matrix-office6.log`（修复后）、`reports\m4\compat-matrix-20261207-181052.txt`
