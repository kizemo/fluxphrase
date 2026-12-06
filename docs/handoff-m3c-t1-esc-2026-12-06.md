# M3c Task 1 交接文档 — FluxPhrase Esc 放弃热键修改路径修复 + 装机取证（2026-12-06）

> 本文自带完整背景 / 目标 / 进度 / 裁决 / 已验证·推断·未验证 / 证据全路径 / 本轮工具坑 / 下阶段计划。
> 新会话只需读本文 + 下面列的指针文件即可掌握全部现状，**不需要回翻派工书或摘要**。

- 项目根：`F:\soft\00selfmade\fluxphrase`
- 分支：`m1-tray-config`（**仓库无远端** ⇒ 只做本地 commit，不 push、不打 tag）
- 基线 commit：`1a5f0b1`（M3b Task 10–14 收口；全 sha `1a5f0b15baab37ddcd6dfa6de13bdc96b8c105d8`）
- 本轮收口 commit：修复与本文同条提交；**commit hash 见台账 §2「Task 15（M3c Task 1）」收口条目**（提交后追加；文档不自含自身所在提交的 hash，沿 M3b 先例）
- 必读指针 1：`F:\soft\00selfmade\fluxphrase\docs\handoff-m3b-2026-12-06.md`（M3b 收口：14 条裁决、34 条装机判据、18+13 条工具坑原文）
- 必读指针 2：`F:\soft\00selfmade\fluxphrase\.superpowers\sdd\plan-m3-cupertino-ui-2026-12-05\progress.md`（M3 全量台账，被 gitignore ⇒ **不进版本库**，Task 15 收口节在提交后追加）
- 指针 3（需要 M3 Task 1–9 原始裁决与 18 条工具坑原文时）：`F:\soft\00selfmade\fluxphrase\docs\handoff-m3-cupertino-ui-2026-12-05.md`

---

## 1. 背景

M3 第一批（Task 1–9，commit `c8e7a07`）与 M3b 第二批（Task 10–14，commit `1a5f0b1`）均已收口：Cupertino UI、窗口收窄（660×540 逻辑 px）、弹窗光标锚定、Alt+. 默认全局热键、设置卡改热键 + 冲突三处提醒，34 条装机判据全绿，详见指针 1。

M3b handoff §5.3 诚实记录了一个缺口：**Esc 放弃热键修改的路径未做装机取证**（M3b 裁决 11 定义语义：捕获态按 Esc = 放弃本次修改、字段恢复上一次合法值、清警示、**卡片不关**；再按一次 Esc 才按「取消」关卡），当时只有代码级保证。

本轮记为 **M3c Task 1**（台账连续编号 Task 15）：补齐该装机取证。取证先证实了真缺陷（修前 BAD=6），修复经历两版（第一版不足、终版真机证实），最终 **39 条判据全绿收口**。M3c 其余待补取证项（托盘气泡视觉、多显示器/DPI 锚定、换键失败 MessageBox）均依赖用户裁决或环境条件，本轮未执行。

---

## 2. 目标与交付

| # | 目标 | 结果 |
|---|---|---|
| 1 | 为「Esc 放弃热键修改」补判别性判据并装机取证 | ✅ 判据 34→37→39（严格超集，M3b 原 34 条一条未改） |
| 2 | 取证发现缺陷则修复并真机复验 | ✅ 修前 BAD=6 → 第一版 lp==0 守卫仍红 → 终版模态循环权威拦截 **CHECKS=39 BAD=0** |
| 3 | 收口四件：本地 commit + 台账收口节 + handoff + 回答正文接力 prompt | ✅ commit hash 见台账 Task 15 条目 |

---

## 3. 缺陷、修复与关键裁决

### 3.1 缺陷（修前装机取证证实）

热键字段存在**未提交修改**（捕获中 / 占位符「按下组合键…」/ 文本≠seed）时按 Esc，**整张设置卡被直接关闭**，用户对模式/级别等其它项的修改一并丢弃——违反 M3b 裁决 11「Esc = 放弃本次热键修改，卡片不关」。修前同脚本取证 BAD=6，红有鉴别力。

### 3.2 修复口径（终版，真机证实）

**不依赖 IDCANCEL 的 lParam**，在设置卡模态循环的**原始 WM_KEYDOWN VK_ESCAPE 处、IsDialogMessageW 翻译之前**权威裁决：

- `HotkeyEditPending(state)` = capturing || hotkey_dirty || 字段文本≠seed ⇒ 调 `AbandonHotkeyEdit` 恢复 seed、清警示、焦点回热键框，**不关卡**；
- 无 pending ⇒ 走原路径关闭整卡（M2/M3 已验证语义不变）；
- IDCANCEL 保留 `lp==0 && HotkeyEditPending` 兜底守卫（覆盖合成消息路径）；
- 真「取消」按钮点击（lp=按钮句柄）任何状态整卡关闭，不被 Esc 守卫吞掉。

**第一版修复作废教训**：只给 IDCANCEL 加 `lp==0` 守卫，装机仍红 ⇒ 真键盘 Esc 的消息路径不走该守卫期望的分支；权威拦截必须放在模态循环原始 WM_KEYDOWN、IsDialogMessageW 翻译**之前**。

**代码位置**（`src/app/src/SettingsDialog.cpp`，649 行 / 27015 B / UTF-8 BOM=True / CR=0，行号本轮盘上回读）：
- `HotkeyEditPending` :131–135；`AbandonHotkeyEdit` :137–150
- IDCANCEL 兜底守卫（`lp==0 && HotkeyEditPending`）:430–443
- WM_KEYDOWN 守卫 :456–466
- **模态循环原始 Esc 拦截 :622–631**（`IsDialogMessageW` 在 :632）

### 3.3 早退归因裁决（环境级装置缺陷，非产品回归）

修后两轮装机均在 phase 3 同签名早退（CHECKS=13 BAD=5）。**先诊断后动手**（不盲重试）：内联 PowerShell 证实前台被 MiniMax Code 自身持有（hwnd=69774、pid=63052），FP_COUNT=0 无残留 FluxPhrase 进程；取证脚本 `Focus-Win` 只互附「前台线程↔目标线程」，**SetForegroundWindow 从未附着的脚本线程调用** ⇒ 被 Windows 前台锁拒绝 ⇒ 管理器压不到前台、齿轮真点击落在遮挡窗上。失败全在 phase 3–5、未达 Esc 判据 ⇒ 与产品修复无关。

**修装置不修判据**：`Focus-Win` 改为把**脚本自己的线程**附进前台输入组（`AttachThreadInput(self,fg)` + `AttachThreadInput(self,target)`，用后解附），失败时 ALT 轻击（`keybd_event 0x12` down/up）兜底重试；**39 条判据一条未动**。修后前台一次跑全绿。

### 3.4 入库范围裁决

- `build/` 整目录被 `.gitignore:1` 命中（本轮 `git check-ignore -v` 证实）⇒ Esc 取证脚本、证据、日志**全部留 scratch 不入库**；本轮 commit 只含 `src/app/src/SettingsDialog.cpp` + 本 handoff。
- 已入库的 4 张 `reports\m3\m3-t9-*.png` 与 `build\m3-t9-summary.txt`（历史 force-add tracked）对应**修前二进制 `879A1890…`**，**绝不覆盖**；修后 T9 验收由 scratch 39 判据证据（`build\m3-t9-esc-summary.txt` 等）承载。
- 有意不入库（沿 M3b）：《FluxPhrase-Development-Plan.md》（用户草稿）+ 7 张 v1 作废截图（`reports\m3\m3-main.png` 等，含别的应用像素）。

---

## 4. 验证结论

### 4.1 已验证（装机实测，39 条判据 0 失败）

取证脚本 `build\m3-t9-esc-verify.ps1`（约 620 行，scratch 不入库）：真 WinForms 宿主窗 + 真鼠标点击 + 真 `keybd_event` 键盘 + 屏幕 BitBlt 抓屏 + 几何/像素判据 + DPI 感知与 Default 桌面自证（非 Default 桌面 exit 3）；phase 0 自带杀进程 + 夹具复制。**必须前台跑**（后台 spawn 断管假红，见 §6 坑 2）。

- **终值（盘上回读）**：`CHECKS=39 BAD=0` / `T9_OVERALL=PASS` / `ESC_EXIT=0`。
- **Esc 判别段（phase 6c）全 PASS，且非「Esc 变无操作」假绿**：
  - `ESC_DIAG alive=True visible=True fg=202220 dlg=202220 focus=398888 mgr_visible=True field=Alt+.`
  - `esc_abandon_keeps_card_open`（第一 Esc 不关卡）/ `esc_restores_previous_hotkey`（字段恢复 `Alt+.`）/ `esc_clears_warning`（warn_len=0）
  - `second_esc_closes_card`（dialog_alive=False ⇒ 第二 Esc 仍关卡）/ `settings_reopened_after_esc`（关后能重开）
- **其余 34 条 T9 判据同绿** ⇒ M3b 验收在修后二进制上重建：锚定 (438,399)=caret 期望；冲突组合 `Ctrl+Alt+Y` 红字 1459px vs 干净卡 46px；启动冲突日志含「全局热键未生效（Alt+.）：该组合键已被其他程序占用」；phase 10 空闲组合探测（候选 Y/B/G/U/J）+ 真取消按钮（`GetDlgItem($dlg,2)`）判据 PASS。
- **门禁（盘上回读）**：`build\gate-m3c-t2.log` 第 272 行 `== 128 tests, 0 failed ==`。
- **产物（盘上回读）**：`build\Release\FluxPhrase.exe` **735232 B** / 2026-12-06 15:00:25 / SHA256 `928A0EC237748B43A81B705B3109E0A6CCBDE553DD64C4A6BEFAF3A1D389BFCA`。修前 `879A1890…`（734720 B）与第一版修复 `61312CF8…`（734720 B）均已作废 ⇒ 指纹已变，非陈旧构建。
- **鉴别力链**：修前同脚本 BAD=6（红有鉴别力）→ 第一版修复装机仍红（证该修不足）→ 终版全绿；好/坏样本各跑过，符合「判据必须有鉴别力」纪律。
- **编码复核（盘上回读）**：SettingsDialog.cpp BOM=True / CR=0（LF）/ 27015 B / 649 行。

### 4.2 推断（未直接量到，但代码路径唯一且自洽）

- IDCANCEL `lp==0 && HotkeyEditPending` 兜底分支：真键盘 Esc 走模态循环原始拦截，兜底只覆盖合成 WM_COMMAND/IDCANCEL 消息路径，未单独装机取证。
- 其它对话框（PhraseDialog/CategoryDialog）Esc=取消语义不受影响：本轮只改 SettingsDialog.cpp，其余对话框模态循环逐字保留（M2/M3 已验证模式）。

### 4.3 未验证 / 不掩盖（诚实边界）

- ~~**Task 7 串行验收本轮未重跑**~~ —— **已闭合（Task 16，见 §9）**：T7 串行验收已在修后二进制 `928A0EC2…` 上重跑全绿（`build\m3-t7-summary-m3c.txt` T7_BAD=0 / T7_OVERALL=PASS，12 跑判据逐字沿用 M3b，仅换期望哈希闸门与输出路径）。本轮 Task 1 改动面由门禁 128 + 39 条装机判据 + 12 跑 T7 三层覆盖。
- **托盘气泡视觉仍未取证**（沿 M3b §5.3：只证了启动冲突日志与设置卡内红字像素两条路径）。
- **多显示器 / 不同 DPI 锚定仍未验证**（只在本机单屏 175% / DPI=168 下验过）。
- **换键失败 MessageBox 分支仍未取证**（正常操作下保存前已被冲突拦截，分支极窄）。
- **主观观感待用户亲自目检**（本模型无图像输入，截图只做像素级统计）。
- 已入库 4 张 T9 截图对应修前二进制（本轮 UI 观感无变化，目检仍有效）；修后视觉证据在 scratch `build\m3-esc-shots\`，不入库。

---

## 5. 证据全路径

**门禁 / 产物**
- `F:\soft\00selfmade\fluxphrase\build\gate-m3c-t2.log` — 本轮门禁全量日志，判定行第 272 行 `== 128 tests, 0 failed ==`
- `F:\soft\00selfmade\fluxphrase\build\Release\FluxPhrase.exe` — 735232 B，SHA256 `928A0EC237748B43A81B705B3109E0A6CCBDE553DD64C4A6BEFAF3A1D389BFCA`

**装机取证（scratch，不入库）**
- `F:\soft\00selfmade\fluxphrase\build\m3-t9-esc-verify.ps1` — 39 判据取证脚本（Focus-Win 已修为附自身线程版）
- `F:\soft\00selfmade\fluxphrase\build\m3-t9-esc-summary.txt` — 取证摘要（**Add-Content 追加式跨 run 累积，读结果用 -Tail**；尾部 `CHECKS=39 BAD=0` / `T9_OVERALL=PASS`）
- `F:\soft\00selfmade\fluxphrase\build\m3-t9-esc-run.log` — 本轮运行日志
- `F:\soft\00selfmade\fluxphrase\build\m3-esc-shots\m3-t9-anchor.png` / `m3-t9-settings-clean.png` / `m3-t9-conflict.png` / `m3-t9-startup-conflict.png` — 修后二进制截图

**复现命令（前台跑，勿后台 spawn）**
```powershell
pwsh -NoProfile -ExecutionPolicy Bypass -File 'F:\soft\00selfmade\fluxphrase\build\m3-t9-esc-verify.ps1'; "ESC_EXIT=$LASTEXITCODE"
```

**历史证据（已入库，对应修前二进制 879A1890…，不覆盖）**
- `F:\soft\00selfmade\fluxphrase\reports\m3\m3-t9-anchor.png` / `m3-t9-settings-clean.png` / `m3-t9-conflict.png` / `m3-t9-startup-conflict.png`（指纹见指针 1 §6）
- `F:\soft\00selfmade\fluxphrase\build\m3-t9-summary.txt`（历史 force-add tracked，CHECKS=34 BAD=0）

**文档 / 台账**
- 本 handoff：`F:\soft\00selfmade\fluxphrase\docs\handoff-m3c-t1-esc-2026-12-06.md`
- 台账：`F:\soft\00selfmade\fluxphrase\.superpowers\sdd\plan-m3-cupertino-ui-2026-12-05\progress.md`（§2 Task 15 收口条目）
- app 日志：`%LOCALAPPDATA%\FluxPhrase\logs\fluxphrase.log`

---

## 6. 本轮工具坑（新增 9 条）

**继承 M3 的 18 条 + M3b 的 13 条**：原文见指针 3 与指针 1 §7（不变）。本轮新增：

1. **SetForegroundWindow 前台锁**：SFW 必须从**已附着到前台输入组的线程**调用；只互附「前台线程↔目标线程」不够，须把**调用线程（脚本自身）**附进去（`AttachThreadInput(self,fg)` + `AttachThreadInput(self,target)`，用后解附）。前台被其它进程持有（本轮是 MiniMax Code 自身）时 SFW 被静默拒绝 ⇒ 管理器压不到前台、真点击落在遮挡窗、判据批量早退。兜底：ALT 轻击（`keybd_event 0x12` down/up）后重试。**先内联诊断前台属主（GetForegroundWindow + GetWindowThreadProcessId）再修装置，不盲重试**。
2. **装机取证必须前台跑**：后台 spawn 子 pwsh 会撞断管 stdin 假红（M3b 坑 11 同源）；本轮前台跑 60s 内完整返回。
3. **取证 summary/log 是 Add-Content 追加式**：跨 run 累积，读结果必须 `-Tail` 或定位本轮段，否则把旧 run 的红当本轮结果。
4. **含 `git check-ignore` 的批命令别设 `$ErrorActionPreference='Stop'`**：check-ignore 对非忽略路径退出码 1 会在 EAP=Stop 下抛错中断批处理。
5. **bash 硬安全政策**：命令内先 cd 再写文件会被拒 ⇒ 全绝对路径、git 用 `-C`、不 cd。
6. **脚本编辑后旧行号引用整体漂移**：本轮 Focus-Win 修复 +14 行（606→约 620），:135 之后的旧行号引用全部 +14 ⇒ 后续引用按 phase 名或重新盘上回读。
7. **插件钩子工具计数是陈旧累计**（跨压缩累积），不代表本 turn 实际调用数；预算纪律以用户记忆单轮 ≤25 为准。
8. **跨项目交接卡不得读**：插件钩子给的 `maintenance\task-state\LATEST.md` 属别的项目，不得当本项目上下文（用户 2026-11-24 指令）；结论/交接一律写本仓库 `docs/`。
9. **Win32 对话框 Esc 修复不生效时先怀疑消息路径**：真键盘 Esc 走模态循环原始 WM_KEYDOWN，IsDialogMessageW 翻译层的 IDCANCEL lParam 不可靠；权威拦截要放在翻译之前（本轮第一版守卫仍红即实证）。

---

## 7. 下阶段计划

1. **用户亲手目检**：M3b 已入库 4 张截图（`reports\m3\m3-t9-*.png`，本轮 UI 观感无变化，仍有效）+ 本轮 scratch 截图（`build\m3-esc-shots\`）；重点看冲突红字是否醒目、弹窗是否贴输入框。
2. **剩余待补取证项（待用户裁决 / 环境条件）**：托盘气泡视觉、多显示器/不同 DPI 锚定、换键失败 MessageBox 分支。
3. ~~**可选：Task 7 串行验收在修后二进制上重跑**~~ —— **已完成（Task 16，见 §9）**：T7 证据已更新到 `928A0EC2…`（`build\m3-t7-summary-m3c.txt` T7_BAD=0 / T7_OVERALL=PASS）。重跑纪律留档：必须串行；环境卫生沿 M3b 坑 10（验收前最小化 YXCalendar/msedge 等抢前台进程）；后台 spawn 子 pwsh 会断管假红 ⇒ 须经 `.cmd ... < nul` 包装。
4. 若继续提纯苹果风（搜索框间距 / 下拉自绘 / 卡片阴影）或热键增强（多组热键 / 托盘菜单列热键 / 冲突占用者提示——系统不提供占用者身份）：**必须重跑门禁与 Task 7 验收**，不得凭感觉改。
5. 边界提醒：**仓库无远端** ⇒ 发布 / push / tag 均需用户当轮授权；`build\` 下脚本与夹具不在版本库内，复现需从盘上取用（M2/M3 同先例）。

---

## 8. 建议技能（下一会话）

- `superpowers:verification-before-completion` — 任何「已修复/全绿/收口」断言前先跑验证命令并盘上回读输出。
- `superpowers:systematic-debugging` — 遇红判据/早退先诊断后动手（本轮 §3.3 是范例）。
- `handoff` — 再收口交接时用；注意落盘位置按用户偏好写**本仓库 `docs/`**，而非该技能默认的临时目录；收口条目自带完整全文。

---

## 9. Task 16 收口（Task 7 串行验收在修后二进制上重跑）

**背景**：Task 1（Esc 放弃热键修改，commit `60cce06`）修复后产物指纹已变为 `928A0EC2…`，但 T7 串行验收的历史全绿证据 `build\m3-t7-summary.txt` 仍对应修前二进制 `879A1890…` ⇒ 证据与产物脱节。Task 16 的目标就是把 T7 证据重建到修后二进制上。

**目标**：在**不改动任何判据**的前提下，于修后二进制 `928A0EC2…` 上重跑完整 T7 串行验收（12 跑），产出独立命名的证据文件（不覆盖 M3b 历史证据）。

**已验证（全部盘上回读）**

- **产物指纹（跑前跑后各回读一次，均一致）**：`build\Release\FluxPhrase.exe` **735232 B** / mtime 2026-12-06 15:00:25 / SHA256 `928A0EC237748B43A81B705B3109E0A6CCBDE553DD64C4A6BEFAF3A1D389BFCA`。smoke-pack 跑完再回读哈希仍为 `928A0EC2…` ⇒ 验收过程未改动产物。
- **判据未被放宽**：runner `build\run-m3-t7-accept.ps1` 的 12 跑判据本体**逐字未动**；仅改两处「装置随产物更新」项——① 期望 exe 哈希闸门 `879A1890…` → `928A0EC2…`；② 输出文件名（summary → `m3-t7-summary-m3c.txt`，每跑日志 → `m3-t7c-<name>.log`，总运行日志 → `m3-t7-run-m3c.log`）。与修前 summary（`build\m3-t7-summary.txt`）逐行比对，12 跑的 RUN 行与 `T7_BAD` / `T7_OVERALL` 判定行格式完全一致。
- **T7 终值**：`build\m3-t7-summary-m3c.txt` 尾部 —— `T7_BAD=0` / `T7_OVERALL=PASS`；`EXE_SHA256=928A0EC2…BFCA`；`DESKTOP=Default`；`MINIMIZED msedge pid=482640` / `MINIMIZED YXCalendar pid=1206540`（环境卫生沿 M3b 坑 10）。runner 总退出码 `T7_CMD_EXIT=0`。
- **12 跑逐条（盘上回读）**：

| 跑 | 期望 | 实测 |
|---|---|---|
| p1-empty / p2-seeded / p3-dialog / p4-status / p5-search | PROBE_RESULT=PASS | EXIT=0 ×5 全 PASS |
| r1-movedown（`-ExpectIdOrder '1,3,2,4'` / `-ExpectSortOrder '1,3,2,4'`）/ r2-boundary（`1,2,3,4` / `0,1,2,3`） | PROBE_RESULT=PASS | EXIT=0 ×2 全 PASS |
| n1-negtree / n2-negdialog（负控） | PROBE_RESULT=FAIL 且 exit≠0 | EXIT=1 ×2，`FAILURES=1`（判红有鉴别力，非一律判绿） |
| iv-input | VERDICT: ALL_PASS | EXIT=0 `VERDICT: ALL_PASS` |
| m1-accept | ACCEPTANCE_RESULT=PASS | EXIT=0 `ACCEPTANCE_RESULT=PASS` |
| smoke-pack | SMOKE_VERDICT: PASS | EXIT=0 `SMOKE_VERDICT: PASS` |

- **m1-accept 内部关键门（盘上回读 `build\m3-t7c-m1-accept.log`）**：真实 600s 空闲等待确实执行（`STEP5` 2026-12-06 16:13:43 → 收尾 16:23:46），`WS_BEFORE=12267520` / `WS_AFTER_600s=12427264` B ≈ **11.852 MB** ≤ 限额 20971520 B（20 MB），`ALIVE=True`，`EXE_BYTES=735232` ⇒ 与 `928A0EC2…` 同一产物；配置字节级还原 `CONFIG_RESTORE_MATCH=True`（原/备份/还原 SHA256 均为 `4339627235D6F268346EFC596194AAC97F63E1952425E306E4796ED718320CF7`，原长 89 B）。
- **p4-status 状态栏判据（盘上回读 `build\m3-t7c-p4-status.log`）**：`STATUS_LEN=14` / `STATUS_SHA=B15CF09E65B6` == `EXPECT_SHA=B15CF09E65B6` / `EXPECT_LEN=14` ⇒ 期望串哈希与 M3b 逐字一致，非重算改写。
- **smoke-pack 明细（`build\m3-t7c-smoke-pack.log`）**：`SMOKE exe=…\build\Release\FluxPhrase.exe bytes=735232 mtime=2026-12-06 15:00:25`；`manager=0x2C164C visible=True title='FluxPhrase 短语管理器' alive=True`；`SMOKE proc_after=0`（退出后无残留进程）。
- **本轮每跑日志**（12 份，scratch 不入库）：`build\m3-t7c-p1-empty.log` / `-p2-seeded` / `-p3-dialog` / `-p4-status` / `-p5-search` / `-r1-movedown` / `-r2-boundary` / `-n1-negtree` / `-n2-negdialog` / `-iv-input` / `-m1-accept` / `-smoke-pack`（`.log`）。
- **入库范围裁决**：本轮全部证据落在 `build\`（被 `.gitignore:1` 忽略，scratch），**不入库**；M3b 历史证据 `build\m3-t7-summary.txt`、`build\m3-t7-*.log`、`reports\m3\m3-t9-*.png`（对应 `879A1890…`）**原样保留未覆盖**。

**推断（未直接量到）**

- 「T7 全绿 ⇒ Esc 修复未引入回归」属**强证据非证明**：T7 判据覆盖 Esc 之外的路径（布局/搜索/排序/负控/输入/验收/打包），Esc 本身由 39 条装机判据覆盖；两者合起来是分层覆盖，而非单点证明。
- 12 跑中 p4-status 的 `TREE_COUNT` / `LIST_COUNT` / `[SKIP] no reorder interaction requested` 三处为**沿用 M3b 的同一判据口径**（本次未新增断言、非本次跳过的产物），不属于「跑过即等于全断言通过」。

**未验证 / 不掩盖**

- **托盘气泡视觉**、**多显示器 / 不同 DPI 锚定**（本机单屏 175% / DPI=168）、**换键失败 MessageBox 分支** 三项仍未取证（需用户裁决或环境条件）。
- **主观观感**仍待用户亲自目检（本模型无图像输入）。
- m1-accept 的 STEP5 是**真实 600s 等待**（本轮确认实际耗时约 10 分钟），任何重跑都需预留同等时长。

**本轮新增工具坑（3 条）**

1. **T7 runner 的期望 exe 哈希是硬编码闸门**：runner 第 16 行原钉死修前 `879A1890…`，对修后产物会直接 `ABORT=exe-hash-mismatch`。换产物后必须同步改该闸门，否则「全绿」根本跑不起来（这一点与其它脚本按路径取 exe、无哈希钉死的做法不同）。
2. **T7 验收必须走 `.cmd ... < nul` 包装**：后台 spawn 子 pwsh 会撞断管 stdin 报 `0xC0000142` 假红；须经 `build\run-t7.cmd`（内部 `pwsh … > m3-t7-run-m3c.log 2>&1 < nul`）启动。
3. **验收类 summary 是 Add-Content 追加式**：本轮改用新文件名 `m3-t7-summary-m3c.txt` 规避跨 run 累积；若复用旧名，读结果必须 `-Tail` 定位本轮段。

**下阶段（留档，待用户定夺）**

1. 用户亲手目检截图并给主观反馈（4 张已入库 M3b 截图 + 本轮 scratch `build\m3-esc-shots\`）。
2. 待补取证项：托盘气泡视觉、多显示器 / 不同 DPI 锚定、换键失败 MessageBox 分支。
3. 若继续提纯苹果风（搜索框间距 / 下拉自绘 / 卡片阴影）**必须重跑门禁与 Task 7 验收**，不得凭感觉改。
4. 边界提醒：**仓库无远端** ⇒ 发布 / push / tag 均需用户当轮授权；`build\` 下脚本与夹具不在版本库内，复现从盘上取用（M2/M3 同先例）。

