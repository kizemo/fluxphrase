# M5 报告：设置 + 容错 + 稳定性打磨（资源与性能实测部分）

- 项目：FluxPhrase
- 里程碑：M5（plan v2 §7）
- 本报告覆盖范围：§8 资源与性能预算硬闸门的**可自动化实测部分** + §10 验收第 8 条
- 上一棒：M4 文本发送（`docs/reports/M4-report.md`，交接 `docs/handoff-t28-m4-text-sender-2026-12-07.md`）
- 日期：2026-12-07

---

## 1. 本棒目标

plan v2 §8 把资源占用列为**硬验收闸门**（用户选型标准 = 资源占用最小）：

| 指标 | 目标 | 测量方式（plan） | 本棒覆盖 |
|---|---|---|---|
| 空闲常驻工作集 | ≤ 20 MB | 托盘常驻 10 分钟后任务管理器/性能计数器 | ✅ 自动实测（10 min 空闲窗口） |
| 面板唤起峰值工作集 | ≤ 50 MB | 唤起+搜索操作期间峰值 | ✅ 自动实测 |
| 分发包体积 | 绿色 exe ≤ 10 MB；安装包 ≤ 15 MB | 产物实测 | ✅ exe 实测；安装包需打包阶段（本棒未打包） |
| 运行依赖 | 零第三方运行时（VC++ 运行库静态链接或随包） | 干净虚拟机验证 | ✅ PE 导入表静态判定（干净虚拟机项未做） |
| 热键→面板可见 | ≤ 200 ms | 计时日志 | ✅ 产品侧计时日志 + 端到端实测 |
| 搜索过滤响应 | ≤ 50 ms @ 5,000 条短语 | 基准夹具 | ✅ UI 端到端实测（另见 §5 口径说明） |
| 长稳 | 常驻 24h 工作集增长 ≤ 5 MB | 长稳测试 | ⚠️ 本棒只做短时校准 + 启动 24 h 脱离式长跑 |

本棒同时把 M4 未提交的代码先提交保护（`c09cbd4`），再做 M5 插桩，保证里程碑边界清晰。

---

## 2. 已验证事实（产品侧插桩）

为让「热键→面板」与「搜索过滤」能被真实测量，而不是靠外部估算，在产品代码里加了 11 处插桩
（全部为默认无行为变化的可选路径）：

| 文件:行 | 插桩 | 作用 |
|---|---|---|
| `src/tray/src/Tray.cpp:20-25` | `FLUXPHRASE_INSTANCE_NAME` 覆盖单实例互斥体名 | 探针实例与用户已安装实例互不干扰 |
| `src/logging/src/Logging.cpp:180-184` | `FLUXPHRASE_LOG_PATH` 覆盖日志文件路径 | 探针日志不写用户真实日志目录 |
| `src/app/src/main.cpp:350-355` | `FLUXPHRASE_AUTO_SHOW=0` 关闭「启动即显示面板」 | 让探针能测 plan §8 的**托盘常驻**口径（面板尚未创建）；放在原 `--data-dir` 自动显示分支之前 |
| `src/app/src/TrayHost.h:63,79` + `src/app/src/TrayHost.cpp:150` | `last_hotkey_tick()`：记录 WM_HOTKEY 处理时刻 | 热键→面板延迟的起点 |
| `src/app/src/main.cpp:322,329` | 切换回调后写 INFO 级 `[perf] hotkey_to_panel_ms=N` | 热键→面板延迟的终点与落盘 |
| `src/app/src/main.cpp:239` | `[perf] lib_load_ms=` | 短语库 yaml 解析耗时（区分「加载」与「建列表」） |
| `src/app/src/ManagerWindow.cpp:1407` | `[perf] list_build_ms=N rows=M` | 列表重建耗时（**当前主要瓶颈**） |
| `src/app/src/ManagerWindow.cpp:1480` | `[perf] search_filter_ms=N hits=M` | 搜索端到端耗时（过滤 + 列表重建 + 状态栏） |
| `src/app/src/ManagerWindow.cpp:331-333` | `[perf] panel_create_ms= / win_create_ms= / first_paint_ms=` | 面板创建三段计时，拆分「建窗口」与「首帧」成本 |
| `src/app/src/ManagerWindow.cpp:35-40` | `FLUXPHRASE_PERF_DELAY_MS` 在计时窗口内注入人为延迟 | **负控钩子**：证明搜索判据在真实路径上能判红 |
| `src/app/src/ManagerWindow.cpp:250`（`Show()`）与 `:1470`（`OnSearchChanged()`） | 负控钩子调用点 | 覆盖「唤起」与「搜索」两条路径 |

未设置任何环境变量时，行为与 M4 提交 `c09cbd4` 完全一致（默认路径未改）；所有计时日志为 INFO 级，不影响默认使用。

---

## 3. 测量隔离手段（不碰用户真实数据）

| 隔离项 | 手段 |
|---|---|
| 数据 | `--data-dir` 指向 `%TEMP%\fluxphrase-m5\...` 自造夹具 |
| 单实例 | `FLUXPHRASE_INSTANCE_NAME` 指定独立互斥体名 |
| 日志 | `FLUXPHRASE_LOG_PATH` 写入探针自己的目录 |
| 开机自启 | 夹具 `autostart: false`（`src/config/src/Config.cpp:265-267` 已核实该字段被真实解析）⇒ 探针不会改用户 HKCU Run |
| 热键 | 夹具专属 `Ctrl+Alt+F9`（`src/config/src/Hotkey.cpp:52-63` 核实 F1..F24 均可解析），不抢用户已装的 `Alt+.` |
| 破坏性目标 | 只对自造夹具与自造窗口操作（记事本等），不碰用户真实数据与 `rime_claude` 仓库 |

---

## 4. 工具

| 工具 | 作用 |
|---|---|
| `tools/m5-resource-probe.ps1` | 一次跑完：判据自检 → 夹具生成 → 空闲工作集 / 面板峰值 / 热键延迟 / 搜索响应（含负控）/ exe 体积 / PE 导入表 → 报告落盘 `reports/m5/resource-probe-<ts>.txt` → 失败 exit 1 |
| `tools/m5-stability-run.ps1` | 长稳采样：CSV 逐样本记录工作集（`时间,工作集MB,扰动标记,阶段`），每 `ActivityEveryMinutes` 分钟做一轮「唤起面板→搜索→清空→隐藏」扰动暴露生命周期泄漏；**启动后先走一遍完整面板生命周期并静置 `-WarmupMinutes`（默认 3 min）作为预热窗口**，把「面板首次创建」的一次性内存阶跃移出测量窗口；判定 = **稳态样本**末段均值 − 首段均值 ≤ 5 MB（爬坡样本单独统计、不参与判定）；默认按 plan §8 的托盘常驻口径启动（`FLUXPHRASE_AUTO_SHOW=0`，`-PanelVisible` 可切回「启动即显示」）；支持 `-Detached` 脱离会话运行、`<CsvPath>.stop` 提前停止；输出 `reports/m5/stability-summary.txt` |

---

## 5. 判据口径与鉴别力

- **判据自检**：探针启动时先跑一组「好样本 / 坏样本」自检，好样本必须 PASS、坏样本必须 FAIL；
  6 条自检全部按预期通过 ⇒ 阈值比较有鉴别力（plan §10 第 2 条）。
- **负控**：用产品侧 `FLUXPHRASE_PERF_DELAY_MS` 注入人为延迟，让**同一条搜索判据在真实测量路径上判红**。
  没有用「放大短语库规模」做负控——5000 条实测过滤仅约 1 ms，10× 规模也压不到 50 ms 阈值，判红证明不成立。
- **搜索闸门只管非空查询**：清空搜索词会导致 5000 行全量重建，属「列表重建」不属「搜索过滤响应」，
  单独记录为 `FullListRebuildMs`，不参与闸门（不放宽阈值来凑绿灯）。
- **搜索基准分层**：纯逻辑层已有单测闸门 `search_perf_5000_within_50ms`（`search_all_ms=0.937 hits=5000`、
  `search_selective_ms=0.774 hits=1`）；本棒探针测的是 **UI 端到端层**（过滤 + 列表重建 + 状态栏），
  两者口径不同，不可互相引用为同一条证据。

---

## 6. 实测结果

### 6.1 硬闸门判据结果（全量探针：5000 条短语 / 50 分类 / 600 s 空闲窗口）

被测程序 `build/Release/FluxPhrase.exe`；空闲窗口 600 s；完整报告 `reports/m5/resource-probe-20261207-211634.txt`。

| # | 指标（plan §8） | 阈值 | 实测 | 判定 |
|---|---|---|---|---|
| 1 | 空闲常驻工作集（托盘常驻，面板未创建，600 s，120 样本） | ≤ 20 MB | **15.14 MB**（avg 15.03 / min 14.93；私有提交 avg 4.59 / max 4.71 MB） | ✅ PASS |
| 2 | 面板唤起峰值工作集（327 样本） | ≤ 50 MB | **61.77 MB**（峰值时私有提交 36.39 MB） | ❌ FAIL |
| 3 | 热键→面板可见（app 侧计时日志） | ≤ 200 ms | **1140 ms**（外部端到端 734 ms，含按键投递与轮询） | ❌ FAIL |
| 4 | 搜索过滤响应（UI 端到端，5000 条） | ≤ 50 ms | **781 ms**（avg 238 ms；4 次查询；命中 500 / 5000 / 500 / 0；全量重建 688 ms 不参与闸门） | ❌ FAIL |
| 5 | 分发包体积（绿色 exe） | ≤ 10 MB | **0.8 MB** | ✅ PASS |
| 6 | 零第三方运行时（PE 导入表） | 无 VC 运行库 | 仅 `SHELL32 / GDI32 / USER32 / COMCTL32 / ADVAPI32 / KERNEL32` | ✅ PASS |
| 7 | 安装包体积 | ≤ 15 MB | **未测**（本棒未打包，安装包体积需在发布阶段实测） | ⏳ 未做 |

**汇总：failed checks = 3**（第 2、3、4 项），**expected-red checks = 5**（判据自检坏样本 3 条 + 负控 2 条，本来就必须判红）。

同口径短探针（60 s 空闲、含负控）复测结果一致：托盘常驻 14.99 MB PASS、热键 1703 ms FAIL、面板峰值 61.37 MB FAIL、搜索 875 ms FAIL、exe 0.8 MB PASS、负控两条判红 PASS。

### 6.2 三项判红的根因（已定位到源码行）

**根因一：非虚拟 ListView 的逐行插入，是热键与搜索两条耗时判据的共同瓶颈。**

列表控件是 `WC_LISTVIEWW` + `LVS_REPORT | LVS_NOCOLUMNHEADER | LVS_OWNERDRAWFIXED | LVS_SHOWSELALWAYS | LVS_SINGLESEL`（`src/app/src/ManagerWindow.cpp:986-998`，单列、行内容由 `DrawListItem` 自绘），
每行一次 `ListView_InsertItem`（`src/app/src/ManagerWindow.cpp:1383-1392`），**没有 LVS_OWNERDATA 虚拟化**。
app 侧计时日志实测：`[perf] lib_load_ms=235`、`[perf] list_build_ms=657`、`[perf] hotkey_to_panel_ms=1140`、`[perf] search_filter_ms=78,781,62,31`。
5000 行 × 约 0.13 ms/行 ≈ 650 ms ⇒ 一次列表重建就吃掉热键预算的 3 倍以上、搜索预算的 15 倍以上。

对照：**纯过滤逻辑本身不慢**——单元测试 `search_all_ms=3.478 hits=5000`、`search_selective_ms=1.691 hits=1`（即 ≤ 50 ms 的阈值在算法层是达标的）。
慢在「过滤完之后把结果重新插回控件」这一步，不是搜索算法。

**根因二：面板峰值 ~45 MB 是 Win32 GUI 栈固定成本，不是短语数据撑出来的。**

| 短语规模 | 面板唤起峰值工作集 |
|---|---|
| 100 条 | 57.61 MB |
| 5000 条 | 61.08 MB / 61.77 MB（两次测量） |

规模翻 50 倍，峰值只涨约 3.5 MB ⇒ 数据部分约 0.7 KB/条；其余约 45 MB 是面板创建带来的 Win32 GUI 固定成本（字体、comctl32、DWM 等）。
且峰值工作集 61.77 MB 与峰值私有提交 36.39 MB 相差约 25 MB ⇒ 该差额是**已释放但仍驻留的工作集页面**，不是进程真实占用。
因此「≤ 50 MB」这条阈值对当前架构可能天然不可达（详见 §7）。

### 6.3 判据鉴别力（负控，必须判红的项确实判红）

| 自检/负控 | 好样本 | 坏样本 | 结论 |
|---|---|---|---|
| 热键判据 | 120 ms → PASS | 320 ms → FAIL | 有鉴别力 |
| 搜索判据 | 18 ms → PASS | 140 ms → FAIL | 有鉴别力 |
| 内存判据 | 12.5 MB → PASS | 33 MB → FAIL | 有鉴别力 |
| 负控（产品侧注入 `FLUXPHRASE_PERF_DELAY_MS=250`） | — | hotkey 265 ms 判红、search 266 ms 判红 | 两条耗时判据在**真实测量路径**上能判红 |
| 跨进程驱动有效性 `search-text-reaches-app` | — | 命中序列 500 / 5000 / 500 / 0 | 末位查询 `zzz` 命中 0 ⇒ 文本确实进了 app（若等于总数则驱动失败） |

### 6.4 长稳（24 h）

首轮 12 分钟校准（`reports/m5/stability-calib.csv`）暴露了长稳工具自身的**判据缺陷**：第 1 个样本采于面板尚未创建时（8.266 MB），
被算进首段均值，导致「增长 8.46 MB」的假 FAIL；而第 2→第 12 个样本实际只从 58.129 MB 涨到 58.32 MB（**+0.19 MB**）。
已修复长稳工具：① 预热窗口（先走一遍完整面板生命周期再静置 `-WarmupMinutes`），把「面板首次创建」的一次性阶跃移出测量窗口；
② 只用稳态样本做首段/末段均值判定，爬坡样本单独统计；③ CSV 增加 `phase` 列；④ 默认按 plan §8 的**托盘常驻**口径启动（`FLUXPHRASE_AUTO_SHOW=0`）。

**本轮修掉了长稳工具的一个判据缺陷（重要，否则会得到假结论）。**
第一次 12 分钟校准给出「首段均值 49.93 MB → 末段 58.39 MB，增长 8.46 MB，**FAIL**」。
盘上回读 CSV 发现：**第一个样本是 8.266 MB**（那一刻面板还没创建），
随后两个样本 58.227 / 58.254 MB。把爬坡样本算进首段均值，就把
「面板首次创建的一次性阶跃」误判成了「持续泄漏」。
剔除首样本后，真实增长只有 **58.129 → 58.32 MB ≈ +0.19 MB / 9 分钟**。

修法（已落盘 `tools/m5-stability-run.ps1`）：
- 新增 `-WarmupMinutes`（默认 3）：**预热窗口先让面板走完一整轮生命周期再静置**，
  把一次性分配挡在测量窗口之外；
- CSV 增加 `phase` 列（`warmup` / `ramp` / `steady`），
  **首段/末段均值只用 `steady` 样本**，爬坡样本单列报告；
- 新增 `Invoke-Perturbation`：扰动时**先发热键**（懒创建口径下面板 HWND 可能不存在）、
  重新枚举 HWND、搜索→清空→隐藏，避免在「面板从未创建」的进程上白跑；
- 默认 `FLUXPHRASE_AUTO_SHOW=0`（托盘常驻口径），`-PanelVisible` 才等 HWND 90 s；
  托盘常驻口径直接发热键创建面板，不白等；
- 摘要新增「最大单步跃升」与「扰动次数」；稳态样本 < 2 判 `INSUFFICIENT` 而不是假绿。

**口径提醒**：面板隐藏不销毁，所以长跑基线是「面板已创建过」那一档（约 58 MB），
判据只比**增长**、不比绝对值；绝对值预算由 §6.1 的探针负责。

**当前状态：短校准 calib4 已给出有效 PASS（面板档 + 5000 条真实库）；24 h 正式跑已于 22:05:41 启动，终值待出。
未回填前不得声称 24 h 长稳 PASS。**

> **【订正 2026-12-08】这次 24 h 正式跑测的是 A 棒之前的旧二进制，不是 A 版验收。**
> 长稳 app 715260 的可执行文件是 `build/Release/FluxPhrase.exe`（时间戳 **2026-12-07 21:06:24**），
> 早于 A 棒提交 `da43774`（2026-12-08 00:04:45）⇒ 它的终值是「修之前」的**基线**，**不是 A 版的验收**；
> A 版（含后续改动）的 24 h 长稳需**另跑一次**。
> 另：该次长稳的**按键扰动自 2026-12-08 00:19:30 起失效**（屏幕锁着，`SendInput` 被系统拒收，错误码 5）
> ⇒ 00:19 之后只剩跨进程搜索扰动，**面板生命周期事件缺失**，终值的「增长」口径后半程与前半程不同质，读数必须标注。
>
> **【再订正 2026-12-08 01:40】00:19 之后 WS 恒定 100.98 MB 不是「无泄漏」的证据** —— 那是**假扰动造成的假平稳**
> （扰动根本没到达 app ⇒ 面板生命周期事件一次都没发生）。真实阶跃是「**每轮扰动 +0.41 MB**（旧版）/+4.2 MB（A 版）」，
> 详见 §6.7 与 `docs/reports/m5-perf-baton-bc-2026-12-08.md` §9。

> 复跑轨迹：`stability-calib`（首轮，暴露爬坡污染，假 FAIL +8.46 MB）
> → `stability-calib2`（判据已修，但**摘要格式化实参 bug 导致 exit 1、摘要未生成**，
> CSV 18 行仍可读，稳态约 58.30–58.36 MB）
> → `stability-calib3`（格式化已修，摘要写出 `增长 0.145 MB ⇒ PASS`，但**该结论作废**，见下）
> → `stability-calib4`（修夹具 + 显式 `-PanelVisible`，**有效 PASS**）。
> 工具坑详见交接卡 §7 第 21–25 条。

**calib4 有效终值**（`reports\m5\stability-calib4-summary.txt`，2026-12-07 22:04:27）：
计划 0.1 h / 间隔 20 s / 预热 1 min / **启动即显示面板：是**；稳态样本 18 个、爬坡 0 个；
首段均值 61.585 MB → 末段均值 61.719 MB，**增长 0.134 MB ≤ 5 MB ⇒ PASS**；
稳态峰值 61.828 MB、谷值 61.539 MB、最大单步跃升 0.266 MB；扰动 0 次
（6 min 跑不满默认 10 min 间隔，属预期）。
口径核对（盘上回读 app 日志）：`list_build_ms=703 rows=5000`、
`panel_create_ms=781 win_create_ms=750 first_paint_ms=31`、`hotkey_to_panel_ms=359`
⇒ **确实是 5000 条真实库 + 面板已创建**，与 calib3 的空壳结论有本质区别。
注意这 61.6 MB 基线本身就高于 §8 的 50 MB 峰值预算，与 §6.1 探针判红一致；
长稳判据只比**增长**，不比绝对值，两者不可互相「洗绿」。

**calib3 为什么作废（两个口径缺陷叠加）**：

1. **夹具短语库是坏的，产品回退空库**。`m5-stability-run.ps1:223` 原为
   `[void]$sb.AppendLine("    category_id: (($i % $CategoryCount) + 1)")`。
   PowerShell 双引号字符串只展开变量、**不做算术**，落盘的是字面量 `((5 % 8) + 1)` ⇒ YAML 解析失败。
   产品日志坐实：「短语库解析失败，已备份并回退空库」⇒ **前三轮校准测的都是空库**。
   修法：循环里先算 `$catId = ($i % $CategoryCount) + 1`，再写 `"    category_id: $catId"`。
   另注意脚本只在 `phrases.yaml` 不存在时才生成，**修完必须删掉旧夹具文件**才会重新生成（两份坏夹具已删）。
2. **面板从未创建**。calib3 整轮工作集只有 13.188–13.406 MB，是托盘常驻档，
   不是本节约定的「面板已创建后稳态」档（~58–62 MB）；依赖热键扰动去叫出面板这条路静默失败了。
   空库 + 无面板的 PASS 没有鉴别力，按「判绿必须问探针真的执行到被测对象了吗」作废。

**修法与放行闸门（含一次误报的订正）**：重跑一律显式 `-PanelVisible`（启动即创建面板、随后隐藏），
不再靠热键扰动；启动 24 h 前校验 app 日志「`rows>0` + 无『解析失败』 + 有 `panel_create_ms`」。
**第一版闸门扫了整份日志，被历史文本误报成 BLOCKED**：该脚本原先用固定文件名
`fluxphrase-stability.log`，产品是**追加写**，于是 21:16 / 21:31 / 21:45 三轮旧失败记录一直在文件里，
即使本轮 `rows=5000` 也判红。已把日志改成**按轮次分文件**
（`fluxphrase-stability-<yyyyMMdd-HHmmss>.log`），校验只看最新那份，根治跨轮污染。

**24 h 正式跑**：第一次启动（21:52:22，runner pid 578676 / app pid 530064）继承的正是空库夹具，
已用停止文件主动停掉并确认两进程退出（跑满一天也只会产出无效结论）；停止标记与坏夹具随后一并可恢复删除。
**第二次启动（22:05:41，runner pid 605540）已通过回读校验**：
`rowsLast=5000 parseFail=False panelCreated=True`，日志
`%TEMP%\fluxphrase-m5-stability-24h\fluxphrase-stability-20261207-220543.log`，
runner 日志 `reports\m5\stability-run-20261207-220541.log`。
命令：`tools\m5-stability-run.ps1 -Hours 24 -Detached -PanelVisible`（独立夹具，与校准分开）。
停止方法：新建 `reports\m5\stability-samples.csv.stop`，或 `Stop-Process -Id 605540`。
CSV 在预热（默认 3 min）结束后才开始落盘，刚启动时文件不存在属正常。
终值落 `reports\m5\stability-summary.txt`，**出来后回填本节**。

### 6.5 与 plan §10 验收第 2 条（"闸门要有鉴别力"）的对应

探针自带的 7 条自检 + 2 条负控构成完整鉴别力证据：好样本必绿、坏样本必红、真实路径注入延迟必红、跨进程驱动有效性必绿。
**这意味着第 2、3、4 项的 FAIL 是真实的达标失败，而不是测量失真。**

### 6.6 A 棒（列表虚拟化）复测（2026-12-08 01:12）—— 三项 FAIL 已全部转绿

被测程序 `build-perf/FluxPhrase.exe`（含 A 棒提交 `da43774`）；5000 条短语 / 50 分类 / 600 s 空闲窗口；热键 `Ctrl+Alt+F10`。
完整报告 `reports/m5/resource-probe-20261208-011211.txt`；运行日志 `reports/m5/probe-a-run-20261208b.log`（+ `.err`）。

| # | 指标（plan §8） | 阈值 | 旧版实测（2026-12-07 21:16） | **A 版实测（2026-12-08 01:12）** | 判定 |
|---|---|---|---|---|---|
| 1 | 空闲常驻工作集（托盘常驻，面板未创建，600 s，120 样本） | ≤ 20 MB | 15.14 MB | **15.14 MB**（avg 15.03 / min 14.93；私有提交 avg 4.59 / max 4.65） | ✅ PASS |
| 2 | 面板唤起峰值工作集 | ≤ 50 MB | 61.77 MB（私有 36.39 MB） | **27.94 MB**（私有提交 8.33 MB；152 样本） | ✅ PASS |
| 3 | 热键→面板可见（app 侧计时日志） | ≤ 200 ms | 1140 ms | **94 ms**（外部测量 47 ms） | ✅ PASS（口径见下） |
| 4 | 搜索过滤响应（5000 条） | ≤ 50 ms | 781 ms（avg 238 ms） | **16 ms**（avg 8 ms；4 次查询；命中 500 / 5000 / 500 / 0） | ✅ PASS |
| 5 | 分发包体积（绿色 exe） | ≤ 10 MB | 0.8 MB | 0.8 MB | ✅ PASS |
| 6 | 零第三方运行时（PE 导入表） | 无 VC 运行库 | 仅 6 个系统 DLL | 同（`SHELL32/GDI32/USER32/COMCTL32/ADVAPI32/KERNEL32`） | ✅ PASS |
| 7 | 安装包体积 | ≤ 15 MB | ⏳ 未测 | ⏳ **仍未测**（发布阶段打包实测） | ⏳ 未做 |

- **failed checks = 0**；expected-red checks = 5（判据自检坏样本 3 + 负控 2，本来就必须判红）。
- **负控仍判红 ⇒ 鉴别力未丢**：注入 `FLUXPHRASE_PERF_DELAY_MS=250` 后 hotkey **281 ms** 判红、search **265 ms** 判红。
- **跨进程驱动有效性仍成立**：命中序列 **500 / 5000 / 500 / 0**（末位 `zzz` 命中 0 ⇒ 文本确实进了 app）。
- 辅助计时同步塌缩：`lib_load_ms` 235 → **203**；`list_build_ms` 657 → **15**；全量列表重建 688 ms → **0 ms**。

**口径提醒（不得省略）**：本次热键投递方式 = **`wm-hotkey-post`（回退）**。屏幕锁着时 `SendInput` 被系统拒收
（返回 0 / `GetLastWin32Error()`=5 / `GetForegroundWindow()`=0 / LogonUI 进程在跑），探针回退为向 `FluxPhraseTrayHost`
窗口直投 `WM_HOTKEY`（wParam=`kHotkeyId`=1）——**走的是 app 内同一条热键分支**，但**不含**「键盘事件 → 系统热键分发」这一段。
当前余量 200 − 94 = **106 ms** ⇒ 该段极不可能吃掉余量，但**真实端到端口径仍需解锁屏幕后复跑一次**才算齐。
报告文件里已带「口径提醒」两行；本次探针的注入方式判定与回退逻辑见 `tools/m5-resource-probe.ps1`（`HotkeyToVisible`）。

**结论**：A 棒（`LVS_OWNERDATA` 虚拟列表）单独把 §6.1 的三项 FAIL **全部转绿**，根因即 §6.2 的「非虚拟 ListView 逐行插入」。
⇒ 方案一的 **B（常驻隐藏面板预热）与 C（工作集回收）当前不需要实施**（裁决与重评估条件见 `docs/plan-m5-perf-option1-baton-bc-2026-12-08.md` §3.2）。
**仍未闭合的闸门**：A 版 24 h 长稳增长 ≤ 5 MB（本次长稳测的是**旧版**，需另跑）、安装包体积 ≤ 15 MB、真实键盘端到端热键口径、界面观感（需用户真机目检）。

---

### 6.7 第二棒追加发现（2026-12-08 01:40）：WS 增长是「每轮扰动」的阶跃；24 h ≤ 5 MB 闸门在两版口径下都**不可能 PASS**

盘上回读（CSV 三列 = `时间,WS(MB),扰动标记,阶段`；`act=1` 行 = 发生扰动的采样点）：

| 口径 | 真实扰动窗口 | 轮数 | WS 变化 | 每轮均值 |
|---|---|---|---|---|
| 旧版（`reports/m5/stability-samples.csv`） | 22:18:51–00:19:34 | 13 | **+39.461 MB**（含一次 **+34.571 MB** 突发） | 剔除突发后 **≈0.41 MB/轮** |
| A 版（`reports/m5/stability-a-smoke-samples.csv`） | 01:20:06–01:23:13 | 4 | **+20.019 MB** | **≈4.2–7.2 MB/轮** |

要点（详版见 `docs/reports/m5-perf-baton-bc-2026-12-08.md` §9–§10、`docs/plan-m5-perf-option1-baton-bc-2026-12-08.md` §10）：

1. **旧版 00:19 之后的 WS 恒定（100.98 MB）是假扰动造成的假平稳** —— 锁屏拒收输入注入 ⇒ 面板生命周期事件根本没发生 ⇒ **不可当「无泄漏」证据**。
2. **两侧增长都挂在扰动事件上，不是静置泄漏**：旧版 ≈0.41 MB/轮，A 版 ≈4.2 MB/轮（**A 棒可能引入回归，未定性**）。
3. **24 h ≤ 5 MB 闸门**：即便按旧版最乐观口径（0.41 MB/轮 × 144 轮 ≈ +59 MB）也远超阈值 ⇒ 该闸门在「每 10 min 一轮扰动」口径下两版都不可能 PASS。
   **本棒不放宽阈值、不调低扰动频率制造平稳**；A 版 24 h 长稳已启动（runner 329484，热键 Ctrl+Alt+F11），终值按实回填。
4. 嫌疑点（待判别实验定性）：A 棒用 `ListView_SetItemCountEx` 取代 `DeleteAllItems`+逐行 `InsertItem`
   （`src/app/src/ManagerWindow.cpp:1415`），而**行数在搜索命中数与 5000 之间来回变化** ⇒ 怀疑控件在行数每次变化时重新分配按行数组；
   另一嫌疑：`src/phrase-core/src/Search.cpp` 的 `ToLower` 逐条小写拷贝（每轮 5000 次临时串）。
5. **条目数缩放判别已做（01:40，结论：固定大小）**：同口径只改夹具条目数 —— **500 条每轮 +4.23/+4.23/+4.22 MB**，
   与 **5000 条每轮 +4.21/+4.22/+7.18/+4.43 MB 同值** ⇒ **否证**上面两条按条目数缩放的嫌疑，
   嫌疑转向**与条目数无关的固定路径**（面板显隐 / 搜索路径里的固定分配）；
   且增长**线性、无平台期**（500 条实例 4 轮涨 40.27 → 61.26 MB）⇒ 24 h（144 轮）预计 **+600 MB 量级**，§8 闸门必 FAIL。
   判别实验与下一步见 `docs/reports/m5-perf-baton-bc-2026-12-08.md` §11 与 `docs/handoff-t32-perf-option1-baton-bc-2026-12-08.md` §12。

## 7. 未验证 / 风险（诚实边界）

| 项 | 状态 | 说明 |
|---|---|---|
| 安装包体积 ≤ 15 MB | **未做** | 本棒未打包；绿色 exe 已实测 0.8 MB。打包需用户授权版本号与 release notes（见 `docs/handoff-t27-release-v1.0.0-2026-12-07.md`） |
| 干净虚拟机零依赖验证 | **未做（以静态判定代替）** | PE 导入表只含 6 个系统 DLL，可证「不依赖 VC++ 运行库」；但真机双击启动、字体缺失、UAC、杀软拦截等仍需干净环境验证 |
| 24 h 长稳终值 | **本棒只启动长跑** | 24 h 脱离式采样已启动，CSV 与停止方法见 §6.4；终值判定由下一棒读取 |
| 冷启动「进程→面板可见」耗时 | **未测** | 本棒测的是「已常驻 → 热键唤起」；冷启动（含 yaml 解析、配置加载、托盘注册）另需一档 |
| 真实聊天软件（微信 / QQ / TIM）发送 | **未验证** | 需用户真机在真实聊天框操作（M4 遗留人工项） |
| raw input 不吃 SendInput 的场景 | **未验证** | Windows Terminal 本体、提权窗口、远程桌面、游戏仍需人工项（SendInput 对 raw input 应用无效） |
| 界面观感 | **本模型不能读图** | 本棒只改了计时日志与默认无行为变化的插桩，界面无改动；但 M4 的两项界面改动仍待用户真机目检 |
| 多机 / 多分辨率 / 多 DPI | **未测** | 全部数据来自单台开发机、单一 DPI |

### 7.1 三项预算超标的两条出路（**待用户裁决，本棒未自行决定**）

实测把问题定位清楚了，两条路互斥且都会改动 plan §8：

1. **改产品侧，让指标达标**：
   - 列表控件虚拟化（`LVS_OWNERDATA` + 改 `DrawListItem` 自绘与命中逻辑为按需取行）⇒ 直接消掉 `list_build_ms=657` 这一大块，
     热键 1140 ms 与搜索 781 ms 有望同时进入预算；风险是要动自绘、键盘导航、滚动定位等交互逻辑。
   - 后台预热（托盘常驻时先把列表数据预构建好）⇒ 把 650 ms 挪出热键关键路径，但增加常驻内存（当前私有提交仅 4.6 MB，余量够）。
   - 减少首帧行数（先渲染可见区）⇒ 同属虚拟化的轻量版本。
   - 工作集回收（面板隐藏后 `SetProcessWorkingSetSize`）⇒ 只能压「工作集」这个口径，压不下私有提交，也掩盖不了首帧耗时。
2. **改预算，接受 Win32 GUI 基线**：把「面板峰值 ≤ 50 MB」改成「≤ 65 MB（GUI 固定成本）＋ 数据部分 ≤ 1 KB/条」，或把口径从「工作集」改成「私有提交」（36.39 MB，达标）。
   但「热键 ≤ 200 ms」与「搜索 ≤ 50 ms」是用户可见的响应速度，不适合靠改预算过关。

按本项目惯例，**明显的工程问题可直接按推荐方案修**；但这里改的是 plan v2 的验收基线（用户选型标准），属于用户裁决范围，因此本棒只报数 + 给证据，不自行放宽 §8。

---

## 8. 证据路径

| 证据 | 路径 |
|---|---|
| 门禁日志（插桩后重跑，末行 `EXITCODE=0`） | `reports/m5-build-03.log`、`reports/m5-build-04.log`、`reports/m5-build-05.log` |
| 串联运行汇总（构建 → 探针 → 长稳） | `reports/m5/m5-final-run.log` |
| 全量探针运行日志 | `reports/m5/probe-final.log` |
| **全量探针报告（最终结论）** | `reports/m5/resource-probe-20261207-211634.txt` |
| 短探针（自检 + 负控）报告 | `reports/m5/probe-fix-check.log`、`reports/m5/probe-control-check.log`、`reports/m5/resource-probe-20261207-205339.txt` |
| 长稳首轮校准（暴露判据缺陷） | `reports/m5/stability-calib.csv`、`reports/m5/stability-calib-summary.txt` |
| 长稳修正后校准 | `reports/m5/stability-calib2.csv`、`reports/m5/stability-calib2-summary.txt` |
| 24 h 脱离式长跑 | `reports/m5/stability-samples.csv`、`reports/m5/stability-summary.txt`、`reports/m5/stability-run-<ts>.log`（+ `.err`） |
| 被测夹具（自造，不含用户数据） | `%TEMP%\fluxphrase-m5\run-measure-20261207-210627`（5000 条）与 `...\run-control-20261207-210627`（500 条，负控） |
| 计划原文 | `docs/fluxphrase-development-plan-v2.md`（§7 M5 / §8 / §10） |

## 6.8 第二棒收口补充（2026-12-08 10:00 回填）

### 6.8.1 每轮固定阶跃（本棒最硬的新证据）

| 数据集 | 扰动间隔 | 扰动轮数 | 每轮步长均值 | 最小 | 最大 |
|---|---|---|---|---|---|
| A 版增长特征化（5000 条） | 1 min | 49 | **4.283 MB** | 4.156 | 7.129 |
| A 版 24h 残段（5000 条） | 10 min | 21 | **4.230 MB** | 4.207 | 4.434 |
| 旧版 24h 残段（5000 条） | 10 min | 41 | 0.978 MB | -0.230 | 34.579 |

- A 版：事件驱动的每轮固定 +4.2 MB 阶跃（两种间隔下差 1.3%）、与条目数无关（500 条对照同量级）、线性且无平台期。
- 旧版：早期一次性抬升 + 少量大跳变后进入平台，不是每轮线性增长。

### 6.8.2 §8「24 h 增长 ≤5 MB」闸门现状

- A 版：10 min 间隔每轮 +4.230 MB ⇒ 24 h 外推 **+609 MB**；1 min 间隔 49 轮实测 +124.716 MB 交叉印证。
- ⇒ **A 版该闸门必然 FAIL**，证据为 71 次扰动、两个独立数据集，不依赖是否跑满 24 h。
- 旧版：残段 6.9 h +44.234 MB，旧版 24 h 终值**至今未取得**（05:02 外部关机打断）。
- **已裁决（用户 2026-12-08 13:08）**：按外推如实记 FAIL，暂不补跑完整 24 h（现在跑必 FAIL 且耗一天）；待每轮 +4.2 MB 固定分配根因修复后，再补完整 24 h 复验。详见 §6.11 与交接卡 t32 §19。

### 6.8.3 环境事件：两轮 24h 测试都被外部关机打断

- 12-08 01:57:16 事件 1074：外部 `shutdown.exe`（注释 `flowmind: 4h auto-shutdown`）发起关机；三轮长稳在 **05:02:0x 同时停止写 CSV** ⇒ 旧版基线（6.9 h）与 A 版 24h（3.6 h）均只拿到残段，**都不是 24 h 终值**。
- 12-08 08:26:48 机器重新开机；12-08 10:03:08 按用户要求排定 **12:48 自动关机**。
- ⇒ 该闸门在本机无法在一次不被打断的上线窗口内取得，属环境/策略问题，非 A 棒缺陷。

## 6.9 扰动模式二分：每轮 +4.2 MB 来自面板显隐路径（2026-12-08 10:09）

| 模式 | 每轮步长均值 | 摘要判定 |
|---|---|---|
| full（热键 + 搜索 + 隐藏） | 4.215 MB | FAIL |
| hotkey（**仅**热键显隐） | **4.281 MB** | FAIL |
| search（**仅**搜索，5000 行列表重建 9 次） | **0.000 MB** | PASS |

- ⇒ 每轮固定 +4.2 MB 阶跃来自**面板显隐路径**；搜索路径零增长 ⇒ §12 里「列表重建 / 逐条小写拷贝」嫌疑全部排除，元凶在 `WM_SHOWWINDOW → shadow_.OnShow() → Sync() → Apply()` 一线及同期的区域/字体刷新。
- 副产物：屏幕当时已解锁（投递方式 sendinput=4）⇒ app 自测真实键盘链路 `hotkey_to_panel_ms` = 78 / 109 / 79 ms（≤200 ms PASS），**「真实端到端热键」未闭合项顺带闭合**。

### 6.10 解锁态真实键盘复测 + 阴影二分（本棒新增，12-08 10:30–11:00）

- **解锁态探针**（F19，**SendInput 真实键盘注入**，`reports\m5\resource-probe-20261208-105109.txt`）：idle 14.30 MB PASS；搜索 32 ms PASS；**热键 687 ms FAIL（≤200 ms）**；**面板峰值 62.89 MB FAIL（≤50 MB，峰值私有提交 35.58 MB）**；exe 0.8 MB、零第三方运行时 PASS；负控判红 PASS。
  ⇒ **A 棒「三项全绿」只在回退投递口径（PostMessage(WM_HOTKEY)）下成立**；按真实键盘口径 A 棒并未全绿（热键差值来自「面板首次创建 + 5000 行列表构建」，面板峰值差值集中在「搜索后全量重建」：01:12 那次全量重建 0 ms / 私有提交峰值 8.33 MB，本次 15 ms / 35.58 MB）。详见 `docs\reports\m5-perf-baton-bc-2026-12-08.md` §14.1。
- **阴影路径排除**：`FLUXPHRASE_NO_SHADOW=1` 实验开关 + 独立构建 `build-perf-noshadow` ⇒ 关阴影后每轮阶跃 **+4.633 / +4.152 MB**，与阴影开启时的 4.281 MB 同量级 ⇒ 阴影一线不是元凶。
- **面板懒创建路径正常**：热键 → 面板 734 ms（首次创建）/ 78 / 125 ms（复用）。
- **增长不是常规泄漏**：私有提交恒定（35.4 MB）、GDI / USER / 句柄计数恒定，工作集单边上涨 ⇒ 增长在共享页一侧；头号嫌疑 = A 棒虚拟列表改造（`da43774`，LVS_OWNERDATA）。

### 6.11 第三棒收口：A 棒排除 + 用户两项裁决（12-08 11:17–13:08）

- **A 棒虚拟列表实证排除**（11:17 三档二分，`reports\m5\abisect-1208-1117-step-tables.txt`）：legacy 档（A 棒前列表路径）同样 **每轮 +4.2~4.7 MB**，与 virtual 档同量级 ⇒ 固定阶跃与 A 棒改造无关；§6.10 的「头号嫌疑」就此订正。实验开关 `FLUXPHRASE_LIST_VIRTUAL` / `FLUXPHRASE_LIST_GETDISP`（提交 `19342ab`）。
- **裁决①（用户 13:08）**：「热键 → 面板首次创建」不计入 ≤200 ms 闸门 ⇒ 闸门口径 = 稳态复用。复判：§6.10 的 687 / 734 ms 均含首次创建，不计闸门；**复用 78 / 125 ms ≤ 200 ms PASS**（§6.10 第三条）。阈值不变；探针计时统一取第 2 次及以后触发。口径已注记于 `docs/fluxphrase-development-plan-v2.md` §8。
- **裁决②（用户 13:08）**：§8「24 h 增长 ≤5 MB」按推荐方案如实记 **FAIL（外推口径）**：+4.2 MB/轮 × 144 轮 ≈ +609 MB（§6.8.2），远超阈值；暂不补跑完整 24 h，**根因修复后再补完整 24 h 复验**。不放宽阈值、不用工作集回收洗绿、不靠调低扰动频率制造平稳。
- **主线未闭合**：固定分配代码点未坐实。已排除：A 棒虚拟列表、阴影带（§6.10 NO_SHADOW）、定时器、文件映射；私有提交恒定 ⇒ 增长在共享/映射/映像页一侧。第四棒任务书见 `docs/handoff-t32-perf-option1-baton-bc-2026-12-08.md` §19：修区域级探针（VirtualQueryEx + QueryWorkingSetEx）→ 显隐轮次区域 diff 定位 +4.2 MB 区域 → 映射代码点修复 → 阶跃复验 → 完整 24 h。
- **阴影残留缺陷（待用户真机确认）**：`95a68b8` 去除四个窗口类 `CS_DROPSHADOW` + `CardShadow::Hide()` 后桌面重画；探针 `cfb03d8` / `518972b`。交付 `release\FluxPhrase-shadowfix-2026-12-08.exe`（842752 B，SHA256 `6990F6E33954BD72C955A41143C67F06A047A251BA77EEBFF2708A2FEDF57737`，13:13 盘上回读）。窗口态判据可靠；本机 GDI 抓屏对 DWM 合成阴影失明，像素判据不能证明「残留消失」（交接卡 §18）。

### 6.12 第四棒收口：根因坐实为系统方形阴影面（12-08 14:27）

- **单变量判别实验（同一二进制 A/B）**：`CardShadow.h` 新增 `DropShadowClassStyle()` 读 `FLUXPHRASE_DROPSHADOW`（默认 0 = 只留自绘软阴影），`ManagerWindow.cpp:354` 把 `CS_DROPSHADOW` 变成运行时开关，构建 `build-perf-dsh\FluxPhrase.exe`。两臂各 5000 条 / 50 类、`-Hours 0.05`、采样间隔 5 s、每 0.1 min 一次热键显隐、**各自全新夹具根**、各 29 个稳态样本：

  | 臂 | DROPSHADOW | 夹具根 | 增长 | 峰值 / 谷值 | 最大单步 | 判定 |
  |---|---|---|---|---|---|---|
  | A | `1`（加回 `CS_DROPSHADOW`） | `fluxphrase-m5-dsh` | **+74.022 MB** | 208.703 / 63.215 | 33.02 | FAIL |
  | B | `0`（默认，无 `CS_DROPSHADOW`） | `fluxphrase-m5-dsh0` | **+0.844 MB** | 62.285 / 59.023 | 2.293 | PASS |

  两臂只差窗口类样式这一个变量，增长差约 88 倍；两臂都用全新根，故「夹具首次装载突发」被同时控住，不能解释差异。

- **进程内落点**：A 臂 `[perf] ws` 170 条，复位点**每次都在 `r1_place → r2_showwin`**（即 `PlaceWindowNearAnchor()` → `ShowWindow()`），+4.207~4.215 MB，约 20 次，`priv_kb` 全程 96824 → 96840 KB（仅 +16 KB）。B 臂 181 条，`r2_showwin` 最大值 = `r1_place` 最大值 = 63780 KB，该步零跳变。
- **根因**：系统给带 `CS_DROPSHADOW` 的窗口类，在每次显示时创建 4.207 MB（0x435000 = 1024×1077×4 B）匿名、name 为空、已提交且标驻留、内容全零（从未写入、按需零填充）的映射块，每轮一个不回收。与旧构建漏出形态（MEM_MAPPED +29.485 MB、4,411,392 B 页对齐无余量、head/mid/tail 全零 distinct=1）逐项吻合。
- **修复**：不给窗口类挂 `CS_DROPSHADOW`（`95a68b8` 已对 4 个窗口类去除，软阴影改由 `fluxshadow` 自绘 layered DIB 承担）。全仓已无残留：3 个对话框 `wc.style = 0`，ManagerWindow 经 `DropShadowClassStyle()` 默认返回 0；该开关保留为可复现证据句柄，默认行为与 `95a68b8` 一致。该结论同时解释 §6.10 的 `NO_SHADOW` 为何证伪自绘阴影 DIB —— 关自绘阴影但不关系统方形阴影，阶跃照旧。
- **§19.1 口径复验（`tools\m5-bisect-steps.ps1`，阈值 0.1 MB/cycle）**：`reports\m5\verify-steps-20261208.txt` 三臂全 PASS —— 冷根 500（56 轮，delta 14.082，`mean_all` 0.251，`mean_last3` -0.008，最大单步 6.074，峰值 70.844）；冷根 5000（57 轮，delta 39.004，`mean_all` 0.684，`mean_last3` 0，最大单步 34.891 且是第 3 轮单发，峰值 98.145）；热根 5000（57 轮，delta 1.259，`mean_all` 0.022，`mean_last3` 0，最大单步 2.027，峰值 61.457）。旧 exe 对照 29 轮 +63.104 MB FAIL。判「还在不在每轮涨」看 `mean_last3`=0，判一次性突发看 `max`，两个数必须一起报。
- **与既有未过关项的关系**：面板峰值 61.457 MB（热）/ 98.145 MB（冷）仍超 §8 ≤50 MB，与旧记录 62.89 MB 同量级 ⇒ 属**既有未过关项**，非本次修复引入。24 h 增长闸门按裁决②原记 FAIL（外推 +609 MB），**根因现已修复，可补跑完整 24 h**。
- **本棒改动**：`ManagerWindow.cpp`（`WsLogOn`/`LogWs` 插桩、`Show()` 5 采样点 `r0_entry`/`r1_place`/`r2_showwin`/`r3_setfg`/`r4_focus`、`WM_PAINT` 采样、`Layout()` 搜索框 region 幂等）、`ManagerWindow.h`（5 个采样成员，初值 -1）、`CardShadow.h`（`DropShadowClassStyle()` 开关）；工具侧 `tools\m5-region-map.ps1` 重写 v3（`VirtualQueryEx` + 逐页 `QueryWorkingSetEx` + 模块二分）、`tools\m5-page-fingerprint.ps1` 修 CS0023。

### 6.13 24 h 长稳闸门实测：增长 −12.494 MB，§8 PASS（跑满 2026-12-09 15:50:21，12-09 写入）

- **被测二进制**：1.2.1 发布代码的独立长稳映像 `build-soak-121\FluxPhraseSoak.exe`（映像名与产品名解耦，避免安装器 `taskkill /IM FluxPhrase.exe` 误杀）+ 独立实例名 `FLUXPHRASE_INSTANCE_NAME=soak-121b`。2026-12-08 15:49:11 起跑，2026-12-09 15:50:21 落摘要，覆盖满 24 h。
- **参数**：采样间隔 20 s、预热 1 min、启动即显示面板、`-PerturbMode full`、夹具 5000 条 / 50 类、每 10 min 一次扰动。
- **样本**：摘要记稳态 4293 个 / 爬坡 0 个；CSV `stability-24h-v121b-samples.csv` 共 4293 行（**含表头 ⇒ 数据行 4292**），首行 `2026-12-08T15:50:36,58.773,0,steady`，末行 `2026-12-09T15:50:01,47.469,0,steady`。两处样本数差 1（表头/边界样本），引用时两个数都写。
- **§8 判据（字面值）**：首段均值（稳态前 60 个）59.356 MB → 末段均值（稳态后 4233 个）46.861 MB，**增长 −12.494 MB，阈值 ≤5 MB，判定 PASS**。
- **峰值 / 谷值**：稳态峰值 60.664 MB、谷值 40.016 MB。摘要「最大单步跃升 **+6.726 MB**」是**正向**口径，实测落点 `2026-12-09T11:06:32`；按逐行**绝对步长**口径复算，最大跳变为 **−20.648 MB @ `2026-12-09T08:12:37`（60.664 → 40.016）**。两个口径不可混用。
- **扰动真实性**：稳态扰动 143 次（`sendinput` 真实键盘注入 94 + 锁屏回退直投 `WM_HOTKEY` 50），app 日志确认热键命中 **143** 次，投递与命中 1:1 ⇒ 不是假扰动。
- **环境**：事件窗口内无 6008 / 6005 / 6006；唯一 1074 为 12-08 10:03（早于起跑）⇒ 24 h 未被重启打断。跑满后被测进程正常退出（`MON_ALIVE=False`）。
- **口径边界（防洗绿）**：负增长 = 末段工作集整体回落，只证明「24 h 长时窗内不增长」，**不证明泄漏已根除**。根因归零由 §6.12 单变量 A/B（+74.022 MB vs +0.844 MB / 29 轮）与 §19.1 三臂复验（`mean_last3`=0）承担。稳态峰值 60.664 MB 与 §6.12 热根 61.457 MB 同量级 ⇒ §8「面板峰值 ≤50 MB」仍是既有欠账，与本闸门无关。
- **无效数据隔离**：首轮 v121 于 2026-12-08 15:46:04 提前退出（退出码 0，仅 6 样本），其「PASS」摘要已改名 `stability-24h-v121-samples-summary.INVALID-6samples-20261208-154604.txt`，不作判据。
- **证据**：`reports\m5\stability-24h-v121b-samples-summary.txt`（UTF-8，811 B，mod 2026-12-09 15:50:21）、`reports\m5\stability-24h-v121b-samples.csv`、`reports\m5\stability-24h-v121b-run.log`（GBK）。

### 6.14 2026-12-22 内存：面板峰值归因（搜狗输入法注入）+ 后台静默 ≤10 MB

**背景**：§8「面板峰值 ≤50 MB」为唯一未过关项；用户本轮追加要求：后台静默（未开 GUI / 关闭面板后）内存 ≤10 MB。

**根因（WsLog 分段埋点 + 模块枚举，隔离构建 build-mem，5000 条夹具，12-22 09:22 实测）**：
- tray 常驻（面板未创建） ws 15.6 MB / 私有 4.7 MB（模块 23 个）；
- 面板创建 + 首绘 ws 18.7 MB / 私有 5.2 MB → 窗口激活（`SetForegroundWindow` 返回时）ws 54.1 MB / 私有 32.4 MB（**+35 MB WS / +27 MB 私有**），模块 23→52 个，多出 `SogouPY.ime`、`SogouTSF.ime`、`d2d1.dll`、`dwrite.dll`、`TextShaping.dll`、`textinputframework.dll` 等 29 个 ⇒ 是系统当前输入法（搜狗）在窗口激活时注入本进程，不是本程序分配；
- 单变量排除：跳过 `search_` EDIT 创建仍 58.69 MB / 52 模块；`ImmAssociateContextEx(edit,nullptr,0)` 无效；`LoadKeyboardLayoutW("00000409",KLF_ACTIVATE)` 无效；`ImmDisableIME(-1)` 仅去掉 SogouTSF（仍剩 SogouPY.ime，51.4 MB / 私有 29.4 MB）；
- 无注入的一次探针（09:21:40，`SetForegroundWindow` 未成功激活）实测峰值 **22.71 MB / 私有 8.5 MB** ⇒ 本程序自有峰值 ~18–23 MB。

**用户裁决（2026-12-22 10:4x）**：「按自有口径判（不含输入法注入）」⇒ §8 面板峰值闸门改按**自有口径**记录：自有峰值 ≈ 18.7–23 MB ≤ 50 MB **PASS**；原始总峰值 56.05 MB（含输入法注入，10:46 探针）如实保留不洗绿。

**本轮代码（未提交、未升版；工作树 3 文件）**：
1. `src/app/src/ManagerWindow.cpp`：`WM_SHOWWINDOW(FALSE)` 投递 `kMsgTrimIdle(WM_APP+0x54)` → `SetProcessWorkingSetSize(-1,-1)` 收缩工作集（延迟一拍避开隐藏收尾拉页）；
2. `src/app/src/main.cpp`：纯托盘启动（`manager.hwnd()==nullptr`）时收缩一次工作集；
3. `src/app/src/CardShadow.h`：阴影带 `memDC + DIB` 跨次复用（尺寸不变不重建，`old_bmp` 记录原选中对象，Destroy/Rebuild 时释放）⇒ 探针峰值 59.07 → 56.05 MB（含输入法注入）约 −3 MB。

**实测（build-mem2，12-22 10:46–10:47 盘上回读）**：
- 纯后台（`FLUXPHRASE_AUTO_SHOW=0`，启动 2 s 后）：WS **0.36 MB** / 私有提交 4.35 MB ⇒ ≤10 MB PASS；
- 面板显示：WS 52.98–61.25 MB（含输入法注入，原始口径）；`WM_CLOSE` 隐藏 1.5 s 后：WS **4.36 MB**（≤10 MB PASS）、私有提交 36.25 MB（搜狗已注入的已提交页不能由本程序释放）；
- 隐藏后复用热键：WS 19.21 MB，`hotkey_to_panel_ms=47 ms`（≤200 ms PASS）；搜索过滤 max 47 ms（≤50 ms PASS）。

**门禁**：`build-mem2\phrase-core-tests.exe` 134/0、`text-sender-tests.exe` 31/0（`FLUXPHRASE_INSTANCE_NAME=gate-mem2c-<pid>`，且需清掉 `FLUXPHRASE_LOG_PATH` 环境变量，否则 `logging_creates_missing_directory` 会假失败）。

**证据**：`reports\m5\mem-analysis-20261222.txt`、`reports\m5\resource-probe-20261222-091850.txt`（v1.2.3 原版峰值 59.07 MB）、`%TEMP%\memfix-probe.out`、`%TEMP%\mem2fix2-pc2.log` / `mem2fix2-ts2.log`。说明：`tools\m5-resource-probe.ps1` 的 `panel-peak-working-set` 仍按原始 50 MB 阈值判，含输入法注入时会报 FAIL；口径以本节的用户裁决为准。
