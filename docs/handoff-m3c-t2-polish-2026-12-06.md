# M3c Task 2 收口交接：苹果风 UI 提纯（下拉自绘 + 搜索框内间距）

> 文档类型：交接文档。新会话读本文件即可掌握背景、目标、进度、下一步与全部产物指针，无需回翻派工书或对话摘要。台账数字一律以盘上回读为准。
>
> 文档状态：2026-12-06 18:2x **最终态**（§7「Task 7 串行验收终值」已补录，全文自洽）。

---

## 1. 背景与目标

- 项目代号 **FluxPhrase**：火流猩输入法（Fluxing）配套的独立短语悬浮调取工具。Windows 常驻托盘，全局热键 `Alt + .` 唤起分类短语面板，鼠标/键盘挑中后把短句打到当前输入框；短语库与 Fluxing 原生兼容、一套数据两端复用。产品需求全表见用户草稿 `F:\soft\00selfmade\fluxphrase\FluxPhrase-Development-Plan.md`（**只读别动**，用户草稿，untracked）。
- 上一轮交接：`F:\soft\00selfmade\fluxphrase\docs\handoff-m3c-t1-esc-2026-12-06.md`（M3c Task 1：Esc 放弃未提交热键修改；含 §9 Task 16 收口节：T7 验收在修后二进制上重跑）。再上一份 `F:\soft\00selfmade\fluxphrase\docs\handoff-m3b-2026-12-06.md`（14 条裁决 + 13 条工具坑原文）。M3 原始裁决与 18 条工具坑见 `F:\soft\00selfmade\fluxphrase\docs\handoff-m3-cupertino-ui-2026-12-05.md`。
- **视觉权威规格**：`F:\soft\00selfmade\fluxphrase\docs\design\ui-proposals-2026-12-05\a-cupertino.html`（方案 A · Cupertino 苹果风；同目录 README.md 是 5 套稿件的对比度裁决记录）。本轮「提纯」的所有目标值均取自该文件的 CSS，不是凭感觉调。
- **本轮任务来源**：用户在上一轮收口时选择「提纯苹果风 UI 并重跑门禁与 T7 验收」（对应上一份 handoff §7.4 留档的待定项：搜索框间距微调 / 下拉自绘 / 卡片阴影）。
- **本轮目标**：① 把「下拉自绘」与「搜索框内间距」两项按规格落地；② 改完必须重跑门禁与 Task 7 串行验收，不凭感觉改；③ 证据更新到新产物的指纹。
- **本轮明确不做**：**卡片阴影**（见 §2.3 理由）。

---

## 2. 本轮交付

### 2.1 已落地（两项）

**A. 下拉自绘（Cupertino select 风格）**

- 规格依据：`a-cupertino.html` 的 `.select { height:32px; border:1px solid #D9D9DE; border-radius:7px; background:#fff; padding:0 10px; }` + 右侧 chevron svg（`m4 6 4 4 4-4`）。
- 改动：`src\app\src\UiTheme.h` 新增 85 行 helper（`UiScale` / `DrawSelectFrame` / `DrawChevron` / `HandleComboDrawItem`）；`PhraseDialog.cpp`（分类）、`CategoryDialog.cpp`（父级分类）、`SettingsDialog.cpp`（上屏方式 + 日志级别）共 **5 个组合框**加 `CBS_OWNERDRAWFIXED`，并接入统一绘制：
  - 关闭态：白底 + 1px `#D9D9DE` 圆角 7 边框 + 左内边距 10 的当前项文字（禁用态转次级色）+ 右侧 chevron；
  - 下拉列表项：选中项蓝底 `#0071E3` 白字，其余白底主文字 `#1D1D1F`；
  - 三处对话框补 `WM_CTLCOLORLISTBOX` 返回白底刷，把系统残留底色压成白。
- 行为未改：选中/取值仍走 `CB_GETCURSEL` / `CB_SETCURSEL` / `CBN_SELCHANGE`，数据绑定（分类 id、模式、级别）一律不动。

**B. 搜索框内间距微调**

- 规格依据：`a-cupertino.html` 的 `.search { height:30px; border-radius:8px; background:#E9E9EE; gap:7px; padding:0 10px; }` + 14×14 放大镜 svg ⇒ 图标起点 10、图标宽 14、文字起点 10+14+7=31。
- 改动（`src\app\src\ManagerWindow.cpp`）：放大镜绘制区 `8..28` → `10..24`；`EM_SETMARGINS` 文字左边距 `30` → `31`。搜索框外形（30 高、圆角 8、底 `#E9E9EE`）与宽度 260 不动（宽度是 M3b「窗口收窄」刻意值）。

### 2.2 改动面与产物（盘上回读）

- 改动：**5 文件 +120 / −5**（`UiTheme.h` +85、三对话框各 +12/−1、`ManagerWindow.cpp` +2/−2）。
- 门禁终值：`build\gate-m3c-t3.log` 判定行 **`== 128 tests, 0 failed ==`**（128 基线不变；本轮改动面是 UI 绘制层，不触碰测试覆盖的逻辑）。
- 新产物：`build\Release\FluxPhrase.exe` **736768 B** / 2026-12-06 17:35:16 / SHA256 **`8F8F4ADE2B0141FFDCB1984B14D4B3EF56DF56C68C36D3DC83DC70F58DFB87AF`**。上一轮 `928A0EC2…BFCA`（735232 B）随之作废。
- 编码家规复核（盘上回读，5 文件全部）：**BOM=True / CR=0 / U+FFFD=0**（UTF-8 BOM + LF）。

### 2.3 本轮明确不做：卡片阴影（决策与理由）

规格里 `.win { box-shadow: 0 24px 60px rgba(20,20,40,.20), 0 2px 8px rgba(20,20,40,.08); }` 是**桌面投影**。Win32 下让「无边框 + GDI 自绘 + 圆角 region」的窗口获得桌面投影只有两条路：

1. `DwmExtendFrameIntoClientArea` 负边距玻璃化 ⇒ 整窗客户区交给 DWM 合成，会破坏现有 GDI 自绘与文字清晰度（Win10 尤其明显），且与自绘圆角 region 冲突；
2. 另做一个 layered 阴影窗跟随主窗移动 ⇒ 需新增一整套窗口生命周期（跟随移动/缩放/DPI/点击穿透/z 序），是结构性改动。

**不与本轮混做的三条理由**：① 阴影与下拉自绘同批回归时，一旦 T7 出问题无法快速归因；② 阴影是纯观感增量，本机无法自动判定效果（模型无图像输入），必须用户目检定稿；③ 现有自绘卡片体系（三个对话框 + 管理器窗口）共用同一套 region/DrawText 惯例，阴影应作为独立批次系统性地做，而不是插进一个「下拉自绘」批次。**下一批次单独做**（见 §8）。

### 2.4 证据保全（不覆盖历史）

- 本轮全部证据落在 `build\`（被 `.gitignore:1` 忽略，scratch，**不入库**）。
- M3b/M3c 历史证据原样保留：`build\m3-t7-summary.txt`、`build\m3-t7-*.log`、`build\m3-t9-esc-summary.txt`、`build\m3-esc-shots\`、`reports\m3\m3-t9-*.png`（对应旧二进制）。
- 本轮新证据另起名：`build\m3-t7-summary-m3c.txt`、`build\m3-t7c-<name>.log`、`build\m3-t7-run-m3c.log`；装机取证脚本输出已改名为 `build\m3-t9-esc-summary-t3.txt` / `build\m3-t9-esc-run-t3.log` / `build\m3-esc-shots-t3\`。

---

## 3. 整体开发计划完成进度（非技术语言）

> 面向不看代码的读者。分三段：**这个软件是干什么的** → **现在做到了哪一步** → **还差什么**。

### 3.1 这个软件是干什么的

一个常驻在 Windows 任务栏右下角托盘里的小工具。平时它不出声、不占屏幕、不抢你正在打的字。你按 `Alt + .`（可自己改）它就弹出一张卡片：左边是分类，右边是这些分类下的常用短句，顶部能搜。你鼠标点一下或用方向键选中、回车，短句就自动出现在你刚才在打字的那个输入框里，然后卡片自己收起。短句库和你原来那套火流猩输入法共用同一份数据文件。

### 3.2 已经做完的部分（对照产品计划的 P0 必备项）

**能用起来的最短闭环已经打通**：托盘常驻、单实例不重复开、热键唤起/隐藏、卡片不抢焦点地浮出来、分类树 + 短语列表 + 顶部实时搜索、鼠标点击与 ↑↓/Enter/Esc 键盘操作、短句打进当前输入框（剪贴板回滚与逐字模拟两种方式可切换，剪贴板原内容用完会还原）、短语与分类的新增/编辑/重命名/删除、拖拽排序、从火流猩原文件一键导入、配置（热键、上屏方式、日志级别、窗口位置记忆）、数据文件损坏容错、错误日志。

**界面这一轮已经从「Windows 默认长相」换成了自己画的苹果风**：无标题栏的圆角卡片、浅灰底 + 白侧栏、系统蓝强调色、发丝分隔线；主界面、编辑短语卡、新建/重命名分类卡、设置卡都统一成一套；窗口还专门收窄过一轮；热键冲突有红字提醒；热键设置卡里按 Esc 会「放弃这次修改」而不是直接关掉整张卡。

**质量闸门是绿的**：每次改动都要过 128 项自动测试 + 12 步真实装机验收（打开卡片、搜索、排序、故意触发错误路径确认判红、真实等待 10 分钟确认后台内存不涨、打包冒烟）。本轮改动后这两道闸门都重跑过。

### 3.3 还没做完 / 没验证的部分（诚实边界）

- **观感最终裁决权在你**：机器只能量像素，不能替你看「够不够像苹果」。本轮换了下拉框长相、挪了搜索框里的间距，需要你亲眼看新截图。
- **没做**：批量导入导出、批量删除与批量移动、二级分类、备注/别名、连续粘贴模式、浅色/深色主题、开机自启、导出备份（这些在产品计划里属于「稳定后再迭代」的一档，目前一行没动）。
- **没验证**：多显示器 / 不同缩放比例下的弹出位置（本机只有一块屏）、托盘气泡的样子、换热键失败时的系统弹窗那条窄分支。
- **没发布**：仓库没有远端，本地提交为主，是否打包分发、发版、贴标签都要你点头才动。
- **卡片阴影**按 §2.3 排到下一批。

---

## 4. 下一阶段任务目标（非技术语言）

1. **你先看新截图给观感**（本轮新装的取证截图在 `build\m3-esc-shots-t3\`，另有已入库的 4 张旧图在 `reports\m3\m3-t9-*.png`）：重点看三处——下拉框现在是不是「白底圆角 + 小箭头」而不是 Windows 那种立体灰框；搜索框里放大镜和文字之间是不是不挤了；设置卡里的「上屏方式 / 日志级别」两个下拉是不是和卡片是一套的。
2. **下一批做卡片阴影**（单独的批次，理由见 §2.3）：目标是让卡片像真 macOS 那样浮在桌面上有一圈柔和投影。这一批只动视觉，不碰任何功能逻辑，完事后同样要重跑门禁与 Task 7 验收。
3. **把剩下三项取证补齐**（需要你配合或换环境）：托盘气泡截图、多显示器/不同缩放比例的弹出位置、换热键失败弹窗那条分支。
4. **功能增强按你的优先级排**：产品计划里「稳定后再迭代」那一档（批量操作、二级分类、连续粘贴、主题切换、开机自启、导出备份）一行都还没动，想先动哪个由你定；每项都按「单独验收」的方式做。
5. **发布由你决定**：仓库没有远端，要不要打分发包、要不要加远端、要不要贴版本标签，都等你发话。

---

## 5. 已验证 / 推断 / 未验证

### 5.1 已验证（全部盘上回读，非复述）

- 门禁：`build\gate-m3c-t3.log` 判定行 `== 128 tests, 0 failed ==`；构建产物 `build\Release\FluxPhrase.exe` 736768 B / SHA256 `8F8F4ADE…B87AF`。
- 12 处代码替换全部以「命中数必须为 1」校验落地（`UiTheme.h` 1 处 + 三对话框各 3 处 + `ManagerWindow.cpp` 2 处）；随后编译报 `DRAWITEMSTRUCT` 成员名错误（写成 `hwnd`，实为 `hwndItem`），修正后重编译通过。
- 5 个改动文件编码家规：BOM=True / CR=0 / U+FFFD=0。
- Task 7 串行验收：**`T7_BAD=0 / T7_OVERALL=PASS`**（12 跑逐条符合期望，详见 §7）；其中 `iv-input` 曾两次因验收期被本会话窗口抢前台而假红，已用「独占前台重跑转绿」闭合（§7.1）。
- 装机取证（T9）：**`CHECKS=39 BAD=0 / T9_OVERALL=PASS`**；本轮 4 张新截图在 `build\m3-esc-shots-t3\`（`m3-t9-anchor.png` / `m3-t9-settings-clean.png` / `m3-t9-conflict.png` / `m3-t9-startup-conflict.png`）。

### 5.2 推断（未直接量到，但路径唯一且自洽）

- 「下拉自绘不影响取值」属推断：取值路径仍是 `CB_GETCURSEL`/`CBN_SELCHANGE`，未改任何数据绑定代码；由 §7 的 p3-dialog / iv-input 判据间接佐证。
- 「自绘列表项在弹出时才可见」属推断：列表项绘制只在 combo 打开时发生，截图证据在 §7 的装机取证段。

### 5.3 未验证 / 不掩盖

- **主观观感未由机器验收**：本模型无图像输入，只能做像素级统计，下拉框/搜索框「像不像苹果」必须你目检。
- **多显示器 / 不同 DPI 锚定**仍未验证（本机单屏 175% / DPI=168）。
- **托盘气泡视觉**、**换键失败 MessageBox 分支**仍未取证。
- **卡片阴影**本轮未做（§2.3），因此本轮产物**没有**桌面投影。
- **主观观感仍待你人眼确认**：机器只能做到像素级统计（T9 的 `CHECKS=39 BAD=0`），「像不像苹果」不能由机器判定；本轮新截图见 `build\m3-esc-shots-t3\`。

---

## 6. 证据全路径

**代码（本轮改动）**
- `F:\soft\00selfmade\fluxphrase\src\app\src\UiTheme.h` — 组合框自绘 helper（+85 行）
- `F:\soft\00selfmade\fluxphrase\src\app\src\PhraseDialog.cpp` — 分类下拉自绘
- `F:\soft\00selfmade\fluxphrase\src\app\src\CategoryDialog.cpp` — 父级分类下拉自绘
- `F:\soft\00selfmade\fluxphrase\src\app\src\SettingsDialog.cpp` — 上屏方式 / 日志级别两个下拉自绘
- `F:\soft\00selfmade\fluxphrase\src\app\src\ManagerWindow.cpp` — 搜索框内间距 2 处

**门禁 / 产物**
- `F:\soft\00selfmade\fluxphrase\build\gate-m3c-t3.log` — 本轮门禁全量日志
- `F:\soft\00selfmade\fluxphrase\build\Release\FluxPhrase.exe` — 736768 B，SHA256 `8F8F4ADE2B0141FFDCB1984B14D4B3EF56DF56C68C36D3DC83DC70F58DFB87AF`

**装机取证（scratch，不入库）**
- `F:\soft\00selfmade\fluxphrase\build\m3-t9-esc-verify.ps1` — 39 判据取证脚本（本轮输出名已改：`-t3` 后缀）
- `F:\soft\00selfmade\fluxphrase\build\m3-t9-esc-summary-t3.txt` / `build\m3-t9-esc-run-t3.log` — 本轮取证摘要与日志
- `F:\soft\00selfmade\fluxphrase\build\m3-esc-shots-t3\` — 本轮截图（用户目检用）

**验收装置（scratch，不入库）**
- `F:\soft\00selfmade\fluxphrase\build\run-m3-t7-accept.ps1` — 12 跑验收 runner（期望 exe 哈希闸门已同步到 `8F8F4ADE…`）
- `F:\soft\00selfmade\fluxphrase\build\run-t7.cmd` — 启动包装（内部 `< nul`，后台跑必须经它）

**文档 / 台账**
- 本 handoff：`F:\soft\00selfmade\fluxphrase\docs\handoff-m3c-t2-polish-2026-12-06.md`
- 上一份：`F:\soft\00selfmade\fluxphrase\docs\handoff-m3c-t1-esc-2026-12-06.md`（含 §9 Task 16 收口节）
- 台账：`F:\soft\00selfmade\fluxphrase\.superpowers\sdd\plan-m3-cupertino-ui-2026-12-05\progress.md`（§2 执行日志，Task 17 收口节在本轮追加）
- 视觉规格：`F:\soft\00selfmade\fluxphrase\docs\design\ui-proposals-2026-12-05\a-cupertino.html` + 同目录 `README.md`
- 产品需求全表（用户草稿，只读别动）：`F:\soft\00selfmade\fluxphrase\FluxPhrase-Development-Plan.md`
- app 日志：`%LOCALAPPDATA%\FluxPhrase\logs\fluxphrase.log`

**复现命令**
```powershell
# 门禁（构建 + 128 测试）
& pwsh -NoProfile -ExecutionPolicy Bypass -File 'F:\soft\00selfmade\fluxphrase\tools\build-and-test.ps1'
# Task 7 串行验收（后台必须经 .cmd，内部有 < nul）
& 'F:\soft\00selfmade\fluxphrase\build\run-t7.cmd'
# 装机取证（前台跑，勿后台 spawn）
& pwsh -NoProfile -ExecutionPolicy Bypass -File 'F:\soft\00selfmade\fluxphrase\build\m3-t9-esc-verify.ps1'
```

---

## 7. Task 7 串行验收终值

> 收尾轮补录（占位见文件头「文档状态」）。判定口径：12 跑判据本体逐字沿用 M3b，只把「期望 exe 哈希闸门」与「输出路径」改到本轮产物；判定 = 日志判定行 ∧ 退出码双条件。

**终值（2026-12-06 18:1x，盘上回读 `build\m3-t7-summary-m3c.txt`）**

```
EXE_SHA256=8F8F4ADE2B0141FFDCB1984B14D4B3EF56DF56C68C36D3DC83DC70F58DFB87AF
DESKTOP=Default
RUN p1-empty     EXIT=0 OK=True | PROBE_RESULT=PASS
RUN p2-seeded    EXIT=0 OK=True | PROBE_RESULT=PASS
RUN p3-dialog    EXIT=0 OK=True | PROBE_RESULT=PASS
RUN p4-status    EXIT=0 OK=True | PROBE_RESULT=PASS
RUN p5-search    EXIT=0 OK=True | PROBE_RESULT=PASS
RUN r1-movedown  EXIT=0 OK=True | PROBE_RESULT=PASS
RUN r2-boundary  EXIT=0 OK=True | PROBE_RESULT=PASS
RUN n1-negtree   EXIT=1 OK=True | PROBE_RESULT=FAIL FAILURES=1
RUN n2-negdialog EXIT=1 OK=True | PROBE_RESULT=FAIL FAILURES=1
RUN iv-input     EXIT=0 OK=True | VERDICT: ALL_PASS
RUN m1-accept    EXIT=0 OK=True | ACCEPTANCE_RESULT=PASS
RUN smoke-pack   EXIT=0 OK=True | SMOKE_VERDICT: PASS
T7_BAD=0
T7_OVERALL=PASS
```

- **12 跑逐条符合期望**：5 条正向 + 2 条重排 = PASS；2 条负控按设计判红（`EXIT=1` + `FAILURES=1`，且被 runner 记为 `OK=True`，证明判据有鉴别力）；`iv-input` 全 PASS；`m1-accept` 全 PASS；打包冒烟 PASS。
- **`m1-accept` 内部**：`STEP1..STEP6=PASS`、`RESIDUAL_PROC=0`、`CONFIG_RESTORE_MATCH=True`、`ACCEPTANCE_ALL_PASS=True`（含真实 600 s 等待段）。
- **exe 指纹跑前跑后一致**：均为 `8F8F4ADE…B87AF`（验收未改动产物）。

### 7.1 `iv-input` 假红的诊断与闭合（本轮关键）

同一份 runner 连跑三轮，前两轮 `iv-input` 判红、第三轮全绿。三轮之间**代码与 exe 完全相同**（指纹 `8F8F4ADE…` 不变），唯一变量是「验收期间谁占前台」：

| 轮次 | 做法 | `iv-input` 结果 | 判红时刻前台（日志 `FG_TRACE`） |
|---|---|---|---|
| 1（带干扰） | 边跑边轮询摘要，会话窗口在前台 | 红 5 项（`EXIT=5`） | `Chrome_WidgetWin_1 pid=63052 title=MiniMax Code` |
| 独立重跑 | 只跑 `iv-input` 一段，前台干净无干扰 | **绿**（`VERDICT: ALL_PASS`，22 项全 PASS） | 宿主 `WindowsForms10.Window.8.app...`（正常） |
| 2（半干净） | 最小化窃取者后跑整轮，但第 100 秒恢复了窗口 | 红 1 项（`EXIT=1`） | `Chrome_WidgetWin_1 pid=63052 title=MiniMax Code` |
| 3（全干净） | 从启动到收尾**全程保持 MCode 窗口最小化** | **绿**（`T7_OVERALL=PASS`） | 宿主窗口（正常） |

- **定性**：红项全部落在「前台归属」类判据（注入后前台应是宿主窗口），而点击行、方向键切选中、焦点在列表/树之间往返、面板自动隐藏、剪贴板还原等**不依赖前台归属**的判据全部 PASS；且判红时刻前台确实是本会话自己的 app 窗口。⇒ **环境假红，不是产品回归**。
- **闭合方式**：不由「解释判红」闭合，而由**独占前台的干净重跑转绿**闭合（独立重跑 + 第 3 轮整套 PASS）。
- **可复现的三轮证据（均保留，未覆盖）**
  - `build\m3-t7-summary-m3c-disturbed.txt` / `build\m3-t7c-iv-input-disturbed.log`（第 1 轮，红 5）
  - `build\m3-t7-summary-m3c-clean2.txt` / `build\m3-t7c-iv-input-clean2.log`（第 2 轮，红 1）
  - `build\m3-t7c-iv-input-rerun.log`（独立重跑，绿）
  - `build\m3-t7-summary-m3c.txt` / `build\m3-t7c-*.log`（第 3 轮，整套 PASS）
- **纪律提醒**：拿到第 3 轮 PASS 的关键是「**全程不释放前台**」——中途恢复一次窗口就会把前台抢回来（第 2 轮的红点正是恢复窗口的那一刻）。

---

## 8. 下阶段计划（工程侧）

1. **用户目检**：本轮截图 `build\m3-esc-shots-t3\`（+ 已入库 `reports\m3\m3-t9-*.png`）；重点看 5 个下拉框与搜索框内间距。
2. **卡片阴影独立批次**（§2.3）：优先评估「独立 layered 阴影窗」路线（不动现有 GDI 自绘路径），做完必须重跑门禁 + Task 7。
3. **剩余取证项**：托盘气泡视觉、多显示器 / 不同 DPI 锚定、换键失败 MessageBox 分支（均需用户裁决或环境条件）。
4. **功能增强**（产品计划 P1 档）由用户排优先级。
5. **边界提醒**：本仓库**无远端** ⇒ 发布 / push / tag 均需用户当轮授权；`build\` 下脚本与夹具不在版本库内，复现需从盘上取用（M2/M3 先例）。

---

## 9. 本轮新增工具坑

1. **`DRAWITEMSTRUCT` 的成员名是 `hwndItem`，不是 `hwnd`**：自绘控件时写 `dis->hwnd` 直接编译失败（tagDRAWITEMSTRUCT 无该成员）；正确是 `dis->hwndItem`。
2. **自绘组合框的 `WM_DRAWITEM` 关闭态判定**：`dis->itemID < 0`（即 `CB_ERR`）才是关闭态；`itemID >= 0` 是下拉列表项，两种必须分开画，否则关闭态会被画成列表项。
3. **改 `build\` 下取证脚本的输出名要连带改目录**：截图目录与 summary 同名规则（`m3-esc-shots\` / `m3-t9-esc-summary.txt`）会覆盖上一轮证据；本轮统一加 `-t3` 后缀（`m3-esc-shots-t3\` / `m3-t9-esc-summary-t3.txt` / `m3-t9-esc-run-t3.log`）。
4. **批量改码用「命中数必须为 N」校验**：PowerShell 侧对每个替换断言命中次数（期望 1），任一不符即抛错，避免"看起来改了其实没改"或"改多处误伤"。
5. **后台任务的 stdin 断管**：`run_in_background` 里直接 spawn 子 pwsh 会撞 `0xC0000142` 假红；必须经 `run-t7.cmd`（内部 `> log 2>&1 < nul`）。
6. **验收期间外部窗口抢前台 ⇒ 上屏类判据假红（本轮实测三次）**：`iv-input` 的「上屏后前台应是宿主窗口」判据依赖真实前台。判红时刻日志里的 `FG_TRACE` 明确记录前台是 `Chrome_WidgetWin_1 pid=63052 title=MiniMax Code`（即本会话自己的 app 窗口），失败项全部集中在「前台归属」类，而点击/方向键/焦点往返/自动隐藏/剪贴板还原全 PASS。**判红 ≠ 产品回归**；结论必须由「独占前台的干净重跑转绿」来闭合，而不是靠解释判红。
7. **要拿到整套 PASS，就必须全程不释放前台**：只最小化已知窃取者（`msedge`/`YXCalendar`/`MiniMax Code`）再跑整轮还不够——中途任何一次「恢复窗口」都会把前台抢回来（2026-12-06 第二轮即在第 100 秒恢复窗口，恰好落在 `iv-input` 用例 B，红 1 项）。正确做法：**从启动到收尾全程保持 MCode 窗口最小化**，跑完再恢复。
8. **最小化前台窃取者的脚本**：`build\minimize-stealers.ps1`（按窗口标题匹配 `MiniMax Code` / `YXCalendar` / `msedge` / `chrome`，调 `ShowWindow(hwnd, 6)`），配套 `build\run-iv-rerun.cmd`（只重跑 `iv-input` 一段）与 `build\run-t7-clean.cmd`（最小化 + 整套 runner）。

---

## 10. 建议技能（下一会话）

- `superpowers:verification-before-completion` — 任何「已修复/全绿/收口」断言前先跑验证命令并盘上回读输出。
- `superpowers:systematic-debugging` — 遇红判据/早退先诊断后动手。
- `handoff` — 再收口交接时用；落盘位置按用户偏好写**本仓库 `docs/`**；收口条目自带完整全文，数字盘上回读。
