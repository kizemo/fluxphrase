# M5 性能优化 · 第二棒 B+C 实测基线与增长归因（2026-12-08）

> 本文档是第二棒（B+C）的实测前置材料。全部数字为**盘上回读**，不从会话摘要抄。
> 命名规范见 `docs/fluxphrase-development-plan-v2.md` §12.1（文件名纯 ASCII，正文可中文）。
> 口径来源：`docs/fluxphrase-development-plan-v2.md` §8（七条预算，不得互相洗绿）。

## 1. 本轮（第二棒）做了什么

| 项 | 状态 | 证据 |
|---|---|---|
| 自读交接卡 t31 + 四份证据文档 | 完成 | 会话内逐份读取 |
| 盘上状态复核（git / 进程 / CSV / 产物） | 完成 | 本文 §2 |
| A 棒 diff 静态审查（`git show da43774` 全量） | 完成 | 11 处编辑确认落盘 |
| 官方语义核实（`LVS_OWNERDATA` 与 `LVS_OWNERDRAWFIXED`） | 完成 | `list-view-window-styles` 页；二者是独立样式，文档未声明互斥 |
| 门禁重建复核（隔离 OutDir `build-perf\`） | 完成 | BUILD_EXIT=0；129/0；31/0 |
| 探针脚本安全审查 + **热键参数 bug 修复** | 完成 | 本文 §5 |
| 探针 **注入被拒自愈改造**（回退投递 + 报告标注口径） | 完成 | 本文 §4.1 / §6 |
| **A 版运行时探针（与长稳并行，含负控）** | **完成：failed checks = 0** | 本文 §4.2；`reports\m5\resource-probe-20261208-011211.txt` |
| **B+C 范围裁决** | **B、C 本棒不实施**（A 单独已全绿） | `docs\plan-m5-perf-option1-baton-bc-2026-12-08.md` §3.2 |
| 24h 长稳终值 | 未出（且本次测的是**旧版**） | 预计 2026-12-08 ~22:05 |

## 2. 盘上状态（2026-12-08 00:19 新鲜回读）

> 2026-12-08 01:02 复核：长稳 runner 605540 / app 715260 **仍存活**，WS 100.98 MB，CSV 已 173 样本持续落盘（末样本 `00:59:47`）。
> 探针第一轮（失败）与第二轮（终值）均在长稳运行期间并行完成，互不干扰。

- git HEAD = `da43774`（A 棒，已推送）；`git status --porcelain -uno` 跟踪文件干净。
- 长稳 runner 605540（pwsh）alive；长稳 app 715260（FluxPhrase）alive，WS 99.46 MB / Private 92.17 MB / 20 threads。
- 长稳 CSV `reports\m5\stability-samples.csv`：130 行，末样本 `2026-12-08T00:18:30,99.508,0,steady`。
- `reports\m5\stability-summary.txt` **仍是旧内容**（21:55:26，样本 0 ⇒ INSUFFICIENT）⇒ **不是本次 24 h 终值**，终值未出前不得声称 24 h PASS。
- 产物：`build-perf\FluxPhrase.exe`（含 A，840192 B，23:59:38）；`build\Release\FluxPhrase.exe`（840704 B，21:06:24）。
- 机器：63.9 GB 总内存 / 38.4 GB 空闲 ⇒ 并行跑探针无内存压力。

### 2.1 关键发现：当前 24h 长稳跑的是**修之前**的二进制

`build\Release\FluxPhrase.exe` 时间戳 **2026-12-07 21:06:24**，早于 A 棒提交 `da43774`（2026-12-08 00:04:45）。
长稳 app 715260 的 Path 就是 `build\Release\FluxPhrase.exe`。

⇒ **本次 24h 长稳测的是 A 棒之前的旧版本，不是 A 版的验收。**

影响：
1. 它的终值是「修之前」的**基线**，可用于量化 A 的改善幅度（AFTER 侧仍需 A 版自己的长稳跑）。
2. 它**不能**用来判定 A 版是否满足 §8 的「24 h 增长 ≤ 5 MB」⇒ A 版（含 B+C）落地后仍需另跑一次 24h。
3. 本棒据此把「等长稳结束再测 A」这个阻塞**解除**：探针用独立互斥体 + 独立热键 + 独立夹具，可与长稳并行。

## 3. 旧版长稳的 WS 增长归因（判据：区分阶跃 vs 斜率 vs 事件）

分析脚本产物：`reports\m5\growth-attribution-20261208.txt`。

| 指标 | 值 | 出处 |
|---|---|---|
| 稳态样本数 | 132（22:08:47 → 00:20:34，跨 2.20 h） | CSV |
| 首 5 均值 → 末 5 均值 | 56.772 → 100.135 MB，**+43.363 MB** | CSV |
| 回归斜率 | **+23.228 MB/h** | CSV 线性回归 |
| 事件计数 | hotkey=14、list_build=29、search_filter=28、panel_create=1 | app 日志 |
| \|Δ\|≥0.3 MB 的跃升次数 | **7** | 逐行 delta |

**关键结论：增长不是均匀泄漏，而是集中在面板生命周期事件上。**

| 时间 | Δ WS | 附近事件 |
|---|---|---|
| 22:18:51 | +4.894 MB | hotkey→list_build→search_filter→list_build→search_filter |
| 22:49:02 | +0.359 MB | 同上 |
| 23:02:05 | +2.141 MB | 无邻近事件（**待查**） |
| **23:39:19** | **+34.571 MB** | hotkey→list_build→search_filter→list_build→search_filter |
| 00:19:34 | +1.699 MB | 同上 |

⇒ 旧的非虚拟 ListView 每次「唤起→搜索→清空→隐藏」循环都把 5000 行文本重新塞进控件内部存储
（`RefreshList` 走 `ListView_DeleteAllItems` + 逐行 `ListView_InsertItem`），控件内部缓冲只增不减 ⇒ 阶跃式增长。
这正是 A 棒（`LVS_OWNERDATA` 虚拟列表）要消除的机制。
`23:02:05` 那次 +2.141 MB 无邻近事件，属**未归因**项，列入待查（不洗绿：可能是采样抖动或另一次未记日志的生命周期）。

**对照基线（旧版探针报告 `reports\m5\resource-probe-20261207-211634.txt`，A 之前）**：
- 托盘空闲 WS max **15.14 MB**（PASS，≤20）
- 面板峰值 WS **61.77 MB**（FAIL，>50）
- 热键 app **1140 ms**（FAIL，>200）；外部测量 734 ms
- 搜索过滤 **781 ms**（FAIL，>50）；全量重建 688 ms
- exe 0.8 MB（PASS）；零第三方运行时（PASS）

### 3.1 泄漏类型鉴别：不是句柄/GDI 泄漏，是堆内存被列表控件内部缓冲占用

对比同一进程（长稳 app 715260）两个时刻的资源计数：

| 时刻 | WS | Private | Handles | Threads |
|---|---|---|---|---|
| 约 22:1x（早前记录） | 99.43 MB | 92.14 MB | **636** | 20 |
| 2026-12-08 00:39（本次） | 100.97 MB | 97.88 MB | **638** | 20 |

外加本次实测：**GDI 对象 153、USER 对象 77**（`GetGuiResources`）。

⇒ 2.2 小时内 Handles 636→638（+2）、GDI/USER 数量稳定 ⇒ **排除句柄泄漏与 GDI/USER 对象泄漏**。
增长是**私有提交（堆内存）的真实占用**，不是工作集页驻留假象，也不是资源句柄泄漏。
与 §3 的事件对齐结论一致：旧版非虚拟 ListView 每次生命周期循环都把 5000 行文本重新灌进控件内部缓冲，只增不减。
这正是 A 棒（`LVS_OWNERDATA`，控件不再持有每行文本副本）要消除的机制。

**判据有鉴别力**：如果增长来自句柄/GDI 泄漏，Handles 与 GDI 计数会随时间单调增长；实测两者基本不变 ⇒ 排除该路径。

## 4. A 版运行时探针（与长稳并行，用 Ctrl+Alt+F10 隔离）—— **终值已出：三项 FAIL 全部转绿**

### 4.1 第一轮：阶段 B 失败，根因是**环境（锁屏拒收输入注入）**，不是 A 棒缺陷

- 命令：
  `pwsh -NoProfile -File tools\m5-resource-probe.ps1 -ExePath build-perf\FluxPhrase.exe -Hotkey Ctrl+Alt+F10 -IdleSeconds 600 -SkipControl`
- 阶段 A 通过：托盘空闲 WS max **15.18 MB**（PASS）；`lib_load_ms=187`。
- 阶段 B 失败：`tools\m5-resource-probe.ps1:565 throw '热键后面板窗口未创建'`。
- 根因四证：`SendInput` 返回 **0** 且 `GetLastWin32Error()`=**5**（ERROR_ACCESS_DENIED）；`GetForegroundWindow()`=**0**；
  **LogonUI 进程在跑 ⇒ 屏幕锁着**，输入队列被安全桌面接管；三组对照（懒创建 / 预建后隐藏 / **旧版二进制**）**全部 TIMEOUT**
  ⇒ 旧版同样失败 ⇒ 差异不在 A 棒；夹具 `config.yaml` 写 `hotkey: Ctrl+Alt+F10`，`Hotkey.cpp:125 ParseHotkey` 解析出
  mods=Ctrl|Alt、vk=0x79，与探针解析一致 ⇒ 也不是热键配置错配。
- 旁证：长稳自己的 `hotkey_to_panel_ms` 只打到 2026-12-08 00:19:30，之后三轮扰动只剩 `list_build_ms`/`search_filter_ms`
  ⇒ 长稳的按键扰动同样自 00:19 起失效，同一环境原因。

### 4.2 自愈改造后第二轮：终值通过，**failed checks = 0**

- 命令（**含负控**，未跳过）：
  `pwsh -NoProfile -File tools\m5-resource-probe.ps1 -ExePath build-perf\FluxPhrase.exe -Hotkey Ctrl+Alt+F10 -IdleSeconds 600`
- 终值报告：`reports\m5\resource-probe-20261208-011211.txt`；运行日志 `reports\m5\probe-a-run-20261208b.log`（+ `.err`）。

| 判据 | 阈值 | 旧版实测 | **A 版实测** | 判定 |
|---|---|---|---|---|
| 托盘空闲 WS max | ≤ 20 MB | 15.14 MB | **15.14 MB**（avg 15.03 / min 14.93；私有提交 avg 4.59 / max 4.65） | ✅ PASS |
| 面板唤起峰值 WS | ≤ 50 MB | 61.77 MB（私有 36.39） | **27.94 MB**（私有 8.33；152 样本） | ✅ PASS |
| 热键 → 面板可见 | ≤ 200 ms | 1140 ms | **94 ms**（外部 47 ms） | ✅ PASS（回退口径） |
| 搜索过滤响应 max | ≤ 50 ms | 781 ms | **16 ms**（avg 8 ms；4 次） | ✅ PASS |
| 绿色 exe | ≤ 10 MB | 0.8 MB | 0.8 MB | ✅ PASS |
| 零第三方运行时 | 无 VC 运行库 | PASS | PASS（6 个系统 DLL） | ✅ PASS |
| 负控（250 ms 人为延迟） | 两条耗时判据都判红 | PASS | **hotkey 281 ms 红 / search 265 ms 红 ⇒ PASS** | ✅ PASS |

- **failed checks = 0**；expected-red checks = 5。
- 跨进程驱动有效性仍成立：命中序列 **500 / 5000 / 500 / 0**。
- 辅助计时：`lib_load_ms` 235 → **203**；`list_build_ms` 657 → **15**；全量重建 688 ms → **0 ms**。
- **口径提醒**：投递方式 = `wm-hotkey-post`（回退直投 `WM_HOTKEY`），`SendInput` 错误码 5；
  ⇒ hotkey 94 ms **不含**「键盘事件 → 系统热键分发」段（余量 106 ms），真实端到端口径需解锁后复跑补齐。
- 隔离手段：① `FLUXPHRASE_INSTANCE_NAME=FluxPhraseM5<tag>` 覆盖单实例互斥体；② `FLUXPHRASE_LOG_PATH` 独立日志；
  ③ `--data-dir` 自造夹具（5000 条 / 50 分类）；④ **Ctrl+Alt+F10**（长稳用 F9）；⑤ 只杀自己启动的被测实例。

**⇒ 范围裁决：A 棒单独已把三项 FAIL 全部转绿 ⇒ 方案一的 B（常驻隐藏面板预热）与 C（工作集回收）本棒不实施**，
裁决依据与重评估条件见 `docs\plan-m5-perf-option1-baton-bc-2026-12-08.md` §3.2。

## 5. 本轮修掉的工具 bug：`m5-resource-probe.ps1` 的 `-Hotkey` 形同虚设

- 旧行为：`$vk = 0x78`（写死 F9）、`$ctrl=$true`、`$alt=$true` **硬编码**；
  而 `-Hotkey` 参数只被写进夹具 `config.yaml`（第 286 行）→ **配置注册的热键与实际发送的按键可以不一致**。
- 后果：传 `-Hotkey Ctrl+Alt+F10` 时，夹具注册 F10、脚本却发 F9 ⇒ 面板永远唤不起来 ⇒ 探针报「热键后面板窗口未创建」假失败；
  且无法与并行运行的其它实例做组合级隔离（本棒并行探针的前提）。
- 修法：新增 `Convert-HotkeySpec`，从 `-Hotkey` 文本解析出 vk/修饰键（支持字母/数字/F1-F24 + Ctrl/Alt；
  Shift/Win 显式拒绝，因为投递端只发 Ctrl/Alt），`$vk/$ctrl/$alt` 改为解析结果。
- 验证：`[System.Management.Automation.Language.Parser]::ParseFile` 语法自检通过（SYNTAX_OK）。
- 这不是「顺手改」：它是本棒并行实测的**前置条件**，且属「根因明确 + 代价可逆 + 有判别性测试兜底」的明显 bug。

## 6. 工具坑（本轮新增，沿用既有）

1. **长稳期间只允许独立 OutDir 构建**（`build-perf\`）；`tools/build-and-test.ps1` 会重编长稳占用的 `build\Release` ⇒ 禁用。
2. **vswhere 必须带** `-latest -products * -requires Microsoft.Component.MSBuild -property installationPath`；
   不带 `-products *` 返回 null ⇒ `Join-Path` 报 Path 为 null、exit 1。
3. **bash 工具的安全策略**：命令里 `Set-Location` 之后写文件会被「写/删目标无法在换目录后安全校验」拦下
   ⇒ 改用绝对路径 + `git -C`。
4. **PowerShell 双引号字符串内不做算术**；`-f` 实参先赋值到变量再拼。
5. **CSV 预热后才落盘**；长稳 `stability-summary.txt` 在跑完前是旧内容，**不能**当终值读。
6. 长稳的 app 日志按轮次分文件（`fluxphrase-stability-<ts>.log`），校验只看最新一份。
7. **单实例与全局热键是两件事**：互斥体可用 `FLUXPHRASE_INSTANCE_NAME` 覆盖；热键是**系统级唯一**资源，
   两个实例注册同一组合时后者 `RegisterHotKey` 失败 ⇒ 并行跑必须换组合。
8. **屏幕锁着时 `SendInput` 被系统拒收**：返回 0、`GetLastWin32Error()`=**5**（ERROR_ACCESS_DENIED）、`GetForegroundWindow()`=**0**，
   且 **LogonUI 进程在跑** ⇒ 输入队列被安全桌面接管。排查「注入类假失败」先查这三项，再怀疑产品代码。
9. **对照实验是区分「环境问题 vs 产品缺陷」的关键**：旧版二进制同样失败 ⇒ 不是 A 棒缺陷；
   反过来，只看新版本失败无法定性。
10. **回退投递必须走 app 内同一条分支**：向 `FluxPhraseTrayHost` 窗口 `PostMessage(WM_HOTKEY=0x0312, wParam=kHotkeyId=1)`
    （`src\app\src\TrayHost.cpp:15` 定义、`:148` 处理分支），否则测的是另一条路径，结论无效。
11. `Marshal.GetLastWin32Error()` 必须**紧跟** `SendInput` 调用读取，否则被后续调用覆盖。
12. **回退口径必须在报告里显式标注**：该路径不含「键盘事件 → 系统热键分发」段 ⇒ 不得当成完整端到端口径。
13. C# 委托在 `public static class` 内必须是 `public delegate`，否则 CS0051「可访问性不一致」。
14. PowerShell `Write-Host "..." -f $Vk`：`-f` 被解析成 `-ForegroundColor` 前缀 ⇒ 必须 `Write-Host ("...{0}..." -f $Vk)`。
15. 探针 stdout 是 GBK 编码（中文乱码）⇒ 关键结论看 `.log.err` 与报告 txt。

## 7. 下一棒（B+C）计划要点

设计约束（来自 `docs\m5-perf-optimization-proposal.md` §5B/§5C）：

- **B 常驻隐藏面板预热**：启动完成后空闲时创建**隐藏**面板（不激活、不抢前台），把库加载与列表预构建移出热键路径。
  代价 = 空闲 WS 从 15 MB 档升到「面板已创建」档（旧版约 58–61 MB）⇒ **必须配 C**，否则打破现有 PASS。
- **C 工作集回收**：面板隐藏且空闲 30–60 s 后 `EmptyWorkingSet`；**唤起路径上不做回收**。
  风险 = 回收后首次唤起有软页错误代价 ⇒ **热键优先**，若回收把热键推回 >200 ms 就调回收阈值或降级策略。
- 若 A 版实测已把热键与搜索转绿 ⇒ B 可降级为「仅数据预热、窗口仍懒创建」（省掉空闲 WS 代价）。
- 若 A 版峰值仍 >50 MB ⇒ 带实测数据请用户裁决改口径或接受 FAIL，**不自行放宽 §8**。

## 8. 诚实边界（本棒未做 / 未验证）

- **A 版运行时终值**：已出 —— `reports\m5\resource-probe-20261208-011211.txt`，**failed checks = 0**
  （空闲 15.14 / 峰值 27.94 / 热键 94 / 搜索 16，详见 §4.2）。**但热键 94 ms 是回退投递口径**（锁屏 ⇒ `SendInput` 被拒），
  不含「键盘事件 → 系统热键分发」段 ⇒ 真实端到端口径**待解锁后复跑补齐**。
- **24h 长稳终值**：未出；且本次长稳测的是**旧版**，A 版的 24h 需另跑（另需一天 wall-clock）。
- **A 版 24h 增长**：未测。**这是 A 棒之后唯一未闭合的 §8 闸门**（≤ 5 MB）。
- **安装包体积 ≤ 15 MB**：未测（M5 阶段也未测，需在发布阶段打包实测）。
- **界面观感**（选中态 / 悬停编辑按钮 / 双击上屏 / 拖拽排序）：本模型不能读图；A 棒改了列表取数路径
  （`LVN_GETDISPINFOW` 供 `LVIF_TEXT|LVIF_PARAM`），选中/焦点态由控件维护是否正常**待用户真机目检**（探针不覆盖观感）。
- **B/C 代码未动手**：本棒裁决 **B、C 不实施**（A 单独已全绿，裁决依据见 plan §3.2）；§4/§5 的设计保留为备选。
- `23:02:05` 那次 +2.141 MB 跃升**未归因**。
- **长稳后半程事件谱与前半程不同质**：按键扰动自 2026-12-08 00:19:30 起失效（锁屏）⇒ 00:19 之后无面板生命周期事件。
  **追记（01:40）**：这正是旧版长稳 WS 在 00:19 之后恒定 100.98 MB 的原因 —— 那段「平稳」是**假扰动造成的假平稳**，
  不能当「无泄漏」证据。见 §9。

## 9. 本棒补充发现：WS 增长是「每轮扰动」的阶跃；24 h ≤ 5 MB 闸门在旧版与 A 版口径下**都不可能 PASS**

### 9.1 旧版长稳：真实扰动窗口 13 轮共 +39.461 MB，其中一次突发 +34.571 MB；其余 12 轮合计仅 +4.89 MB

盘上回读 `reports\m5\stability-samples.csv`（采样 60 s，扰动每 10 min）全部 `act=1` 行的 WS：

```
22:18:51  61.746     23:29:16  64.980   ← 23:39:19 前最后一次扰动
22:28:54  61.980     23:39:19  99.559   ← 单步 +34.571 MB（最大一次跃升）
22:38:58  62.016     23:49:23  99.348
22:49:02  62.410     23:59:27  99.336
22:59:05  62.410     00:09:30  99.414
23:09:09  64.824     00:19:34 101.207   ← 真实扰动最后一轮（app 日志末条 hotkey 00:19:30 佐证）
23:19:12  64.945     00:29:37 起恒定 100.977–100.98（**扰动已失效 ⇒ 假平稳**）
```

- 真实扰动窗口 22:18:51–00:19:34 共 **13 轮**：WS **+39.461 MB**；剔除 23:39:19 那次 **+34.571 MB** 突发后，
  其余 12 轮扰动 + 期间 1 次未归因跃升（23:02:05 **+2.141 MB**）合计仅 **+4.89 MB ≈ 0.41 MB/轮**。
- 00:19:34 之后 WS 恒定，是因为按键扰动被锁屏拒收 ⇒ 面板生命周期事件根本没发生 ⇒ **假扰动 ⇒ 假平稳**。

### 9.2 A 版冒烟：每轮扰动稳定 **+4.2 MB**（与旧版不同量级）

`reports\m5\stability-a-smoke-samples.csv`（0.07 h，扰动每 1 min，锁屏下走 WM_HOTKEY 回退）：

| 时刻 | WS (MB) | 步长 | act |
|---|---|---|---|
| 01:19:04 | 27.723 | — | 0 |
| 01:20:06 | 31.934 | **+4.211** | 1 |
| 01:21:08 | 36.137 | **+4.219** | 1 |
| 01:22:10 | 43.320 | **+7.183** | 1 |
| 01:23:13 | 47.742 | **+4.433** | 1 |

冒烟摘要 `reports\m5\stability-a-smoke-summary.txt`（盘上回读）：增长 11.838 MB（阈值 5 MB ⇒ FAIL，**但窗口仅 ~3.5 min**）、
稳态峰值 47.742 MB、最大单步跃升 7.183 MB、扰动投递方式 `wm-hotkey-post=5`、
**app 日志确认的热键命中数 = 5** ⇒ 扰动是真的，不是假扰动。

### 9.3 判读（**未定性**）

1. **两侧都是「每轮扰动阶跃」，不是「静置泄漏」**：旧版 ≈0.41 MB/轮（外加一次 34.6 MB 突发）、A 版 ≈4.2 MB/轮。
2. **A 棒可能引入「每轮 +4.2 MB」的回归**（旧版同口径 0.41 MB/轮，差一个量级）。嫌疑：A 棒把
   `ListView_DeleteAllItems` + 逐行 `InsertItem` 换成 `ListView_SetItemCountEx`，而**行数在「搜索命中数 ↔ 全部 5000」之间来回变化**
   ⇒ 怀疑控件在行数每次变化时重新分配按行数组，旧路径则复用已分配容量。**这是假设，需判别实验定性**（§10 已启动）。
3. **对 §8 闸门的直接影响**：即使按旧版口径（0.41 MB/轮 × 144 轮 ≈ +59 MB），24 h 增长也**远超 ≤ 5 MB** ⇒
   该闸门在「每 10 min 一轮扰动」口径下**旧版与 A 版都不可能 PASS**。这是下一棒一号问题，本棒无法闭合。
4. **不改口径、不洗绿**：§8 阈值（≤ 5 MB）不因实测难看而放宽；A 版 24 h 终值按实回填。

## 10. 本棒已启动的在跑实验与长稳（2026-12-08 01:25 起）

| 用途 | runner pid | 被测二进制 | 热键 | 计划 | CSV / 摘要 |
|---|---|---|---|---|---|
| **A 版 24 h 长稳**（§8 唯一未闭合闸门） | 329484 | `build-perf-a24h\FluxPhrase.exe`（SHA256 `0E5F018F…F5AB88`，与 `build-perf` 同指纹的独立副本） | Ctrl+Alt+F11 | 24 h，扰动每 10 min | `reports\m5\stability-a24h-samples.csv` / `stability-a24h-summary.txt` |
| 增长曲线特征化（每 1 min 一轮，约 50 轮） | **786488**（首轮 594864 因互斥体撞名早退，见 §11.4） | `build-perf\FluxPhrase.exe` | Ctrl+Alt+F12 | 0.85 h | `reports\m5\stability-a-growth-samples.csv` / `-summary.txt` |
| **条目数缩放判别**（500 条 vs 5000 条） | 518812 | `build-perf\FluxPhrase.exe` | Ctrl+Alt+F13 | 0.25 h | `reports\m5\stability-a500-samples.csv` / `-summary.txt` |

- 24 h 跑用**独立副本** `build-perf-a24h\`（只复制 `FluxPhrase.exe`）⇒ 本棒后续重编 `build-perf\` 不会污染在跑的 24 h 实验。
- 三个热键互不相同（全局热键是系统级唯一资源）；旧版长稳仍占 Ctrl+Alt+F9。
- 工具修复已入库：`354a701`（`tools\m5-stability-run.ps1`：`-Hotkey` 解析 + 自适应投递 + 摘要新增「扰动投递方式 / app 日志热键命中数」两行判据）。

## 11. 条目数缩放判别：每轮阶跃是**固定大小**（与条目数无关）⇒ 嫌疑从「按行分配」转向「面板显隐」

### 11.1 实验设计（判别式）

同一口径（A 版二进制、扰动每 1 min、锁屏下 WM_HOTKEY 回退投递、app 日志确认热键命中数 > 0），
只改夹具条目数：**500 条** vs **5000 条**。
- 若每轮阶跃**随条目数缩放** ⇒ 按行分配（如 `ListView_SetItemCountEx` 的按行数组、`Search.cpp` 的逐条小写拷贝）；
- 若每轮阶跃**不变** ⇒ 固定大小分配（与条目数无关的路径）。

### 11.2 实测（盘上回读）

| 夹具 | 每轮 WS 阶跃（`act=1` 采样点） | 结论 |
|---|---|---|
| **500 条**（`reports\m5\stability-a500-samples.csv`，8 轮，01:27:53–01:36:10） | **+4.231 / +4.231 / +4.218 / +4.465 / +7.176 / +4.191 / +4.184 / +4.324 MB** | 与 5000 条**同值** |
| 5000 条（`reports\m5\stability-a-smoke-samples.csv`） | **+4.211 / +4.219 / +7.183 / +4.433 MB** | 基准（首个扰动步长 +4.253 MB，与 500 条首轮 +4.231 MB 同值） |

⇒ **每轮阶跃 ≈ 4.2 MB 是固定大小，与条目数无关**：

1. **否证**「`ListView_SetItemCountEx` 按行数组重分配」这一首要假设（那会随条目数缩放）；
2. **否证**「`src\phrase-core\src\Search.cpp` 的 `ToLower` 逐条小写拷贝」作为主因（同理是按条目数缩放）；
3. 嫌疑转向**与条目数无关的固定路径**：面板显隐（`ToggleVisible` → 显示/隐藏 → 重绘/重排），
   或搜索路径里与条目数无关的固定分配（**尚未逐项排除**，下一棒的任务）。

### 11.3 增长是线性的，不是平台期

A 版 500 条实例 8 轮扰动（01:27:53–01:36:10）WS **25.738 → 66.980 MB（+41.242 MB，均值 +5.16 MB/轮，其中一轮 +7.18 MB）**，
旧实例同样未见平台期 ⇒ **泄漏无上限** ⇒ 24 h（144 轮）预计 **+600 MB 量级**，§8 闸门必 FAIL。

旁证（A 版 24 h 长稳实例，扰动间隔 10 min）：首轮扰动在 app 日志 01:36:47（`hotkey_to_panel_ms=15`），
CSV 01:36:49 采样点 WS 30.766 → **35.082 MB（+4.316，act=1）** ⇒ 与上面的每轮 +4.2 MB 一致。

**另有一处未归因的空闲台阶**：A 版 24 h 实例在 **01:32:46** 无扰动、无 app 日志事件的情况下 WS 由 27.895 → 30.758 MB
（**+2.863 MB**）。一次性的空闲阶跃，与「每轮 +4.2 MB」是两件事，**未归因**（不强行解释）。

### 11.4 本棒新增工具坑（第 16、17 条）

16. **同秒启动两轮长稳 ⇒ 命名互斥体撞名**：实例名 = `FluxPhraseStab$tag`，旧 tag 只有秒级时间戳 ⇒
    同一秒启动的两轮拿到同一个 tag ⇒ 第二个被测实例**静默退出**（app 日志首行：「检测到已有实例，静默退出（退出码 0）；
    命名互斥体已存在（ERROR_ALREADY_EXISTS，错误码 183）」）⇒ 长稳跑成 **0 个样本 + 摘要判 INSUFFICIENT**，
    极易被误读成「A 版跑不起来」。**已修**：tag 加 PID（`tools\m5-stability-run.ps1`），并在预热扰动后
    显式检查 `$proc.HasExited` 直接报错，不再静默产出 INSUFFICIENT。
17. **app 日志文件名 = `<夹具根>\fluxphrase-stability-<app 启动秒>.log`**，与 runner 的 tag 不同步
    （runner 传 `FLUXPHRASE_LOG_PATH`，实测 app 仍按自己的启动时间命名）⇒ 查日志要按**夹具根 + 时间戳**找，
    不要按 runner 的 tag 猜文件名。

