# M5 三项性能预算 FAIL · 产品侧优化方案（供用户裁决）

状态：**仅方案，未动任何产品代码**（brainstorming HARD-GATE：批准后才进 writing-plans → 实现）。
撰写：2026-12-07，发布棒 t30。所有实测数字均盘上回读自 `docs/reports/M5-report.md`、
`docs/fluxphrase-development-plan-v2.md` §8（263-277 行）与本轮 grep/公网实测；证据路径见 §8。

## 1. 背景与现状

plan §8 把资源与性能预算列为**硬验收闸门**（用户选型标准 = 资源占用最小）。
M5 全量探针判定：3 PASS + 3 FAIL + 安装包当时未测（本发布棒已实测 PASS，见下表）。
探针自带 7 条自检 + 2 条负控全部有效（M5-report §6.3/§6.5）⇒ **三项 FAIL 是真实达标失败，不是测量失真**。

| 指标 | 预算（plan §8） | 实测 | 判定 |
|---|---|---|---|
| 空闲常驻工作集 | ≤ 20 MB（托盘常驻 10 min） | 14.99 MB | PASS |
| 热键→面板可见 | ≤ 200 ms | 全量探针 1140 ms；短探针 1703 ms；calib4 面板已创建档 359 ms | **FAIL** |
| 面板唤起峰值工作集 | ≤ 50 MB（唤起+搜索期间峰值） | 5000 条：61.08 / 61.77 MB（两次）；短探针 61.37 MB；**100 条也要 57.61 MB** | **FAIL** |
| 搜索过滤响应 | ≤ 50 ms @ 5000 条 | 短探针 875 ms；app 日志 `search_filter_ms=78,781,62,31`（多次测量，照录） | **FAIL** |
| 绿色 exe 体积 | ≤ 10 MB | 840,704 B（v1.1.0） | PASS |
| 安装包体积 | ≤ 15 MB | 392,594 B（v1.1.0，本发布棒实测） | PASS |
| 零第三方运行时 | 无 VC++ 运行库依赖 | PE 导入表仅 6 个系统 DLL（静态判定；干净虚拟机未做） | PASS |
| 24 h 长稳增长 | ≤ 5 MB | calib4 +0.134 MB PASS；24 h 正式跑在跑，终值待出（未回填前不得声称 PASS） | 进行中 |

## 2. 根因（已定位到源码，本轮盘上复核）

1. **非虚拟 ListView 逐行插入**——热键与搜索两条耗时判据的共同瓶颈。
   样式 `LVS_REPORT | LVS_NOCOLUMNHEADER | LVS_OWNERDRAWFIXED | LVS_SHOWSELALWAYS | LVS_SINGLESEL`，
   **无 `LVS_OWNERDATA`**（`src/app/src/ManagerWindow.cpp:986-998`，M5-report §6.2）；
   每行一次 `ListView_InsertItem`（本轮 grep 复核：`ManagerWindow.cpp:1401`，`lParam = 短语 id`）；
   `list_build_ms=657`（探针）/ `703`（calib4），5000 行 × 约 0.13 ms/行。
   自绘 `DrawListItem` 用 `ListView_GetItemText` 取行文本（本轮 grep 复核：`ManagerWindow.cpp:1185`）。
   **纯过滤算法不慢**：单测 `search_all_ms=3.478`（hits=5000）、`search_selective_ms=1.691` ⇒
   慢在「过滤完把结果重新插回控件」，不是搜索算法。
2. **首启关键路径叠加窗口创建与库加载**（面板懒创建）：
   `win_create_ms=750`、`panel_create_ms=781`、`lib_load_ms=235`、`first_paint_ms=31`（calib4 app 日志）。
3. **峰值工作集由 Win32 GUI 固定成本主导**：100 条短语峰值已 57.61 MB，5000 条只多约 3.5 MB
   （约 0.7 KB/条）；峰值 WS 61.77 MB vs 峰值私有提交 36.39 MB，差约 25 MB 是
   **已释放但仍驻留的工作集页面**，不是进程真实占用（M5-report §6.2）。

## 3. 能否靠改产品解决（逐项判断）

| FAIL 项 | 产品侧可解性 | 依据与边界 |
|---|---|---|
| 搜索 ≤ 50 ms | **能，高置信** | 虚拟化后控件更新 O(1)（`SetItemCount` + 重绘），纯算法 3.478 ms ≪ 50 ms |
| 热键 ≤ 200 ms | **能，中高置信，须组合拳** | 单靠虚拟化不够：首启仍有 win_create 750 + lib_load 235；面板已创建档实测 359 ms 也超标。须「常驻隐藏面板预热」把创建/加载/预构建移出热键路径 + 虚拟化消掉 show 时重建。warm 359 ms 的构成未细分，实现时先用现有三段计时细分；**以探针复测为准，不预先许诺** |
| 峰值 WS ≤ 50 MB | **不确定，有结构性风险** | 100 条已 57.61 MB ⇒ 固定成本主导。理论上 ~25 MB 已释放驻留页可回收（`EmptyWorkingSet`），若有效峰值可逼近私有提交档（36.39 MB + 共享页）；但预算口径是「唤起+搜索操作期间」，页面正被活跃使用，操作中回收的效果与耗时代价**须实测**。虚拟化可再省控件行存储（MB 级）。若实测仍 > 50 ⇒ 需用户裁决改口径（私有提交 ≤ 50 MB，实测 36.39 已达标；或 ≤ 65 MB GUI 基线 + 数据 ≤ 1 KB/条）或接受 FAIL 并记录。**不洗绿** |

**交互约束（重要）**：常驻预热会把空闲 WS 从当前 14.99 MB（PASS）推高到面板已创建档 ⇒
**必须配套「隐藏后工作集回收」**，否则保住两条耗时判据的同时会打破空闲 ≤ 20 MB 这条现有 PASS。
回收又可能给下次唤起带来软页错误开销 ⇒ 回收时机必须与热键延迟联测（见 §5C）。

## 4. 方案选项与取舍

- **方案一（推荐）：产品组合修** = A 列表虚拟化 + B 常驻隐藏面板预热 + C 工作集回收。
  不动 plan §8。工作量约 **2.5–3 人日**。热键/搜索预期转绿；峰值 WS 取决于 C 的实测效果（§3 边界）；
  空闲档由 C 保护。可拆两棒：先 A（即方案二内容），再 B+C。
- **方案二：最小改动** = 仅 A 虚拟化。约 **1–1.5 人日**。搜索高置信转绿；
  热键首启仍 FAIL（750 ms 窗口创建还在关键路径），warm 档能否进 200 ms 待实测；峰值 WS 基本不动。
  适合作为方案一的第一步，单独做则留两条红。
- **方案三：产品 + 口径混合** = A（或 A+B+C）+ 把峰值 WS 口径改为「私有提交 ≤ 50 MB」
  （实测 36.39 MB，达标）或「≤ 65 MB GUI 基线 + 数据 ≤ 1 KB/条」。
  **修改 plan §8 属用户裁决范围**（用户选型标准）。热键/搜索是用户可见的响应速度，
  不适合靠改口径过关，仍须产品侧达标。
- 不推荐：纯改口径不动产品。

## 5. 推荐方案设计要点（方案一）

**A. 列表虚拟化（ManagerWindow 列表层）**
- 样式加 `LVS_OWNERDATA`；新增 `LVN_GETDISPINFO` 处理，从 app 侧短语数组按需供给 text/lParam。
- `RefreshList` 改为「维护过滤索引向量 + `ListView_SetItemCount` + 重绘」，删除逐行 `InsertItem`（:1401）；
  `OnSearchChanged` 同理（过滤算法本身不动，单测已证 ≤ 50 ms）。
- `DrawListItem`（:1185）建议改为直接访问 app 侧数组：OWNERDATA 下 `ListView_GetItemText`
  会走 `LVN_GETDISPINFO` 消息往返，逐行自绘时是不必要的开销。
- 选中/键盘导航/滚动定位改为「过滤索引 → 短语 id」映射（现状 `lParam = id`）。
- 回归重点：M2 搜索、M3 选中与上屏、探针负控判据必须保持鉴别力。

**B. 常驻隐藏面板预热**
- 启动完成托盘注册后，空闲时创建**隐藏**面板（不激活、不抢前台），完成库加载与列表数据预构建；
  热键路径只剩 `ShowWindow` + 前台切换 + O(1) 刷新。保留 `FLUXPHRASE_AUTO_SHOW` 语义。
- 代价：启动耗时与空闲 WS 上升 ⇒ 必须配套 C；若空闲 ≤ 20 MB 保不住，
  降级为「仅数据预热、窗口仍懒创建」（接受首启 FAIL）并如实上报，由用户裁决。

**C. 工作集回收**
- 面板隐藏且空闲 30–60 s（实现时实测定参）后 `EmptyWorkingSet`
  （或 `SetProcessWorkingSetSize(-1,-1)`）；**唤起路径上不做回收**。
- 实测回收后首次唤起的软页错误代价；若把热键推回 200 ms 以上，调空闲阈值或回收策略（热键优先）。
- 峰值实验：唤起+搜索操作期间、列表重建完成后尝试一次回收，观察峰值能否压进 50 MB、
  是否引入可感知卡顿；结论以实测为准，不预先许诺。

## 6. 工作量与验证计划

| 项 | 估计 |
|---|---|
| A 虚拟化 + 回归 | 1–1.5 人日 |
| B 常驻预热 | 0.5 人日 |
| C 回收 + 峰值/空闲联测 | 0.5 人日 |
| 集成复测 + 打包发布 | 0.5 人日 |
| **合计** | **约 2.5–3 人日**（可拆 2–3 棒） |

24 h 长稳复跑另需一天 wall-clock（可与其他工作并行），且**必须等当前 v1.1.0 的 24 h 跑完**
（热键单实例注册，双实例互相干扰；当前跑预计 2026-12-08 ~22:05 出终值）。

验证顺序（每步过闸才进下一步）：
1. 全量门禁：phrase-core-tests **129** + text-sender-tests **31**，0 failed；
2. 探针复跑：空闲/热键/峰值/搜索四判据 + 7 自检 + 2 负控（鉴别力必须保持）；
3. 空闲 10 min 口径复测（保护 ≤ 20 MB 现有 PASS）；
4. 24 h 长稳复跑（新代码、独立夹具、显式 `-PanelVisible`、预热口径）；
5. 打包 + 站点/GitHub 发布（版本号 v1.1.1 或 v1.2.0 届时另裁）。

构建隔离：长稳在跑期间一律独立 OutDir（本轮 `build-v1.1.0\` 模式）+ NSIS `/DFLUXPHRASE_EXE` 覆盖，
**不得覆盖 `build\Release\FluxPhrase.exe`**（被长稳进程占用）。

## 7. 需要用户裁决的点

1. **方案选择**：一 / 二 / 三（方案一可拆棒：先 A 后 B+C）。
2. 若产品优化后峰值 WS 实测仍 > 50 MB：接受改口径（私有提交或 ≤ 65 MB），还是接受 FAIL 并记录。
3. （发布棒顺带）GitHub Release v1.1.0 + tag 是否同步建（站点渠道已上线并验证）。

## 8. 证据路径

- 预算原文：`docs/fluxphrase-development-plan-v2.md` §8（263-277 行）
- M5 报告：`docs/reports/M5-report.md`（§6.1 判定表 / §6.2 根因 / §6.3 鉴别力 / §6.4 长稳与 calib4 / §7.1 两条出路）
- 探针终报：`reports/m5/resource-probe-20261207-211634.txt`
- calib4 摘要：`reports/m5/stability-calib4-summary.txt`；app 日志：`%TEMP%\fluxphrase-m5-stability-24h\fluxphrase-stability-20261207-220543.log`
- 源码复核点：`src/app/src/ManagerWindow.cpp:986-998`（样式）、`:1185`（GetItemText）、`:1401`（InsertItem）；`RefreshList` / `OnSearchChanged` / `DrawListItem` 函数
- 发布与公网验证证据：`docs/handoff-t30-release-v1.1.0-2026-12-07.md`、`docs/release-notes-v1.1.0.md`
