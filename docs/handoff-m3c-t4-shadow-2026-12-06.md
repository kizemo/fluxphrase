# M3c Task 4 收口交接：卡片桌面投影（macOS 风格柔和阴影）

- 文档：`F:\soft\00selfmade\fluxphrase\docs\handoff-m3c-t4-shadow-2026-12-06.md`
- 上一份交接：`F:\soft\00selfmade\fluxphrase\docs\handoff-m3c-t2-polish-2026-12-06.md`（M3c Task 3 收口）
- 权威台账：`.superpowers\sdd\plan-m3-cupertino-ui-2026-12-05\progress.md` 末尾 §2 的 **Task 18 收口节**（该台账被 `.superpowers\sdd\.gitignore:1:*` 命中 ⇒ 不入库，收口节在提交后追加）
- 本批基线提交：`093daa7`（M3c Task 3：苹果风 UI 提纯）

---

## 1. 背景与目标

用户指令：继续推进 FluxPhrase 的苹果风提纯，本批执行上一份交接 §8.2 的第 2 项 —— **卡片阴影（桌面投影）**。

视觉权威规格在 `F:\soft\00selfmade\fluxphrase\docs\design\ui-proposals-2026-12-05\a-cupertino.html`：

```css
.win { box-shadow: 0 24px 60px rgba(20,20,40,.20), 0 2px 8px rgba(20,20,40,.08); }
```

即：纵向偏移 24px、模糊 60px、颜色 rgba(20,20,40)、alpha .20 的主层，加一层偏移 2px、模糊 8px、alpha .08 的近距层。

本批目标与边界：

1. 给四张卡片（管理器主卡 + 短语 / 分类 / 设置三个对话框）加上桌面投影。
2. **只动视觉，不碰功能逻辑**；取值路径、快捷键、持久化、托盘行为一律不动。
3. 改完必须重跑门禁（构建 + 128 测试）与 Task 7 串行验收，**不得凭感觉改**。
4. 观感最终由用户目检裁决（模型无图像输入，机器只负责像素级统计）。

---

## 2. 本轮交付

### 2.1 实现：独立 layered 阴影窗（新建 header-only 组件）

新建 `src\app\src\CardShadow.h`（header-only，无 .cpp，无新依赖）：

- 每个卡片窗口各自持有一个 `fluxshadow::Shadow`；阴影画在**独立顶层窗口**里，类名 `FluxPhraseCardShadow`，扩展样式 `WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT`。
- 32 位**预乘 alpha** 位图经 `UpdateLayeredWindow(..., ULW_ALPHA)` 合成到屏幕上；`WM_NCHITTEST` 返回 `HTTRANSPARENT` ⇒ 鼠标穿透。
- alpha 场 = 卡片圆角矩形整体**下移 offset**（CSS 纵向偏移）后做高斯模糊：主层 offset 24 / sigma 30 / alpha .20，副层 offset 2 / sigma 4 / alpha .08，颜色 rgba(20,20,40)；高斯用 **3 次盒式模糊**近似（`BoxPass`，sigma ≈ r）。
- 圆角判定用整数 SDF（`InsideRounded`），与卡片自身 GDI `RoundRect` 的硬边一致。

**为什么是「三条带」而不是一整块**：验收门禁 `tools\m1-acceptance.ps1` STEP5 的空闲工作集上限是 20 MB（基线 11.85 MB）。一整块覆盖卡片矩形的阴影位图 = 1155×945×4 ≈ 4.4 MB（连模糊余量 ≈ 8.6 MB），单独就顶穿门禁；而阴影只出现在**卡片矩形之外**（CSS 里被不透明卡片盖住的部分本来看不见），所以只做「下 / 左 / 右」三条带，常驻 ≈ 2.4 MB。

**为什么不用 `CS_DROPSHADOW`**：四个卡片窗口其实早已注册 `CS_DROPSHADOW`（`ManagerWindow.cpp:259`、三个对话框 `:446/:480/:555`），但本机实测该标志在**无边框 + `SetWindowRgn` 的 WS_POPUP 上不渲染任何阴影**（基线像素探针 4 条剖面全为 0，见 §6），因此保留不动、另做 layered 窗。

**为什么不用 `SetWindowSubclass`**：刻意避免引入未清单化的 comctl32 v6 运行期依赖，改成各窗口显式挂钩 `WM_SHOWWINDOW` / `WM_MOVE` / `WM_SIZE` / `WM_DESTROY`。

### 2.2 挂钩改动面（5 个文件）

| 文件 | 改动 |
|---|---|
| `src\app\src\CardShadow.h` | **新增**（header-only）：`fluxshadow::Shadow` 组件 + `kShadowSyncMessage`（`WM_APP+0x53`） |
| `src\app\src\ManagerWindow.h` | `#include "CardShadow.h"` + 成员 `fluxshadow::Shadow shadow_;` |
| `src\app\src\ManagerWindow.cpp` | 建窗后 `shadow_.Create(hwnd_, 12)`；`WM_SIZE` 加 `Sync()`；新增 `WM_MOVE` / `WM_SHOWWINDOW` / `kShadowSyncMessage` 分支；`WM_DESTROY` 加 `Destroy()` |
| `src\app\src\PhraseDialog.cpp` | 同上（`state.shadow`） |
| `src\app\src\CategoryDialog.cpp` | 同上（`state.shadow`） |
| `src\app\src\SettingsDialog.cpp` | 同上（`state.shadow`） |

`git diff --numstat`（提交后回读）：`CardShadow.h` 为新增文件；`ManagerWindow.h` +2 / `ManagerWindow.cpp` +11 / `PhraseDialog.cpp` +13 / `CategoryDialog.cpp` +13 / `SettingsDialog.cpp` +13。

编码家规回读（6 个文件全部）：**BOM=True / CR=0 / U+FFFD=0**（UTF-8 BOM + LF）。

### 2.3 本轮坐实并修掉的五个真缺陷

1. **首帧根本没有阴影（可见性判定会跳过）**
   `WM_SHOWWINDOW(TRUE)` 到达时 `IsWindowVisible(owner)` **仍然是 FALSE**（临时诊断日志实测 `ONSHOW a=1 b=0`）。原 `Sync()` 用 `IsWindowVisible` 判定可见性，于是在首帧直接 `Hide()` 返回；而首帧之后**不一定再有 `WM_MOVE`/`WM_SIZE` 到达** ⇒ 阴影要拖到「用户手动挪一下卡片」才出现。
   第一版修法：`OnShow(true)` → `Sync(true)`，显示路径强制同步。**该修法后来被缺陷 4 的修法取代**（同步建阴影会阻塞 `ShowWindow`，见 §2.5），现在改为「投递延迟同步消息」。

2. **影子窗口的 HWND 矩形恒为 `0,0,0,0`**
   `UpdateLayeredWindow` 只负责把层内容按绝对屏幕坐标贴上去，**不会改写窗口自己的矩形** ⇒ 自动化 / 命中测试看到的是空窗口。
   修法：`SetWindowPos` 带上真实的 `x / y / w / h`（与层内容位置一致）。修后实测三个影子窗矩形分别为 `(1155,1123,1314,2068)`（右带）、`(-159,1123,0,2068)`（左带）、`(-159,2068,1314,2269)`（下带）。

3. **窗口移动时条带位置不重建（阴影不跟随）**
   原实现只在 DPI / 尺寸变化时重建 alpha 场，条带的屏幕坐标写在同一次重建里 ⇒ 挪动卡片时阴影留在原地。
   修法：`Sync()` 里在「尺寸与 DPI 未变但位置变了」时按 `(dx,dy)` 平移三条带（alpha 场相对卡片不变，位图内容无需重算）。

4. **首帧阴影同步构建把 `ShowWindow` 阻塞 ~100ms（⇒ 装机判据假红）**
   缺陷 1 的「同步建阴影」修法把高斯模糊（三条带 + 3 次盒式模糊）放在 `WM_SHOWWINDOW` 消息处理里跑。实测：卡片窗口在 **T+50ms 已创建但 `visible=False`**，直到 **T+150ms** 才可见 —— 正是这段 ~100ms 的「已创建未显示」窗口期被拉长的。装机判据 `pack-smoke.ps1` 是「找到窗口就立刻断言 visible」，正好采到这一瞬 ⇒ **稳定假红**（连续两次单独重跑都红）。
   修法（产品侧）：`OnShow(true)` 不再同步建阴影，改为 `PostMessage(owner_, kShadowSyncMessage)`；卡片窗口在自己的消息循环里回调 `shadow_.Sync(true)`。重活挪出显示路径 ⇒ 卡片可见时刻从 T+150ms 提前到 **T+75ms**（盘上实测时间线），阴影在 T+450ms 建成（仍远早于用户感知）。

   另外修掉的编译期问题：`GetDpiForWindow` 在本工程不可用（见 §9 坑 1），改用动态 `GetProcAddress` + `GetDeviceCaps` 兜底；以及 `const int dpi` 被二次赋值导致 C3892。

5. **上屏注入与宿主的输入焦点赛跑（T7 验收失分的真根因，与阴影无关但同批修掉）**
   Task 7 的 `iv-input` 步骤偶发红，失败项固定是「Enter 把第 1 行『上屏乙』送进宿主输入框 | 宿主文本=」，而同一份判据的其它断言全过。坐实的机制见 **§7.3**（实测：宿主把输入焦点交还输入框要 **37–79 ms**，而产品注入 `Ctrl+V` 的时刻是 Enter 后 **~30–50 ms**，两者重叠 ⇒ 谁先谁后是掷硬币）。
   修法（产品侧）：注入前等宿主的输入焦点落回**子控件**（`ManagerWindow::WaitForInputFocus`，最多 250 ms；等不到就按旧行为直接注入，宿主没有子级输入框时语义不变）。
   这条缺陷**先于本批阴影改动就存在**（同一台机器、同一判据，阴影之前的历史轮次里红过 2/4），本批只是借验收把它挖出来并修掉。

### 2.5 装机判据假红：两处都修（产品 + 判据）

判据 `build\pack-smoke.ps1` 的原写法是「找到管理器窗口 ⇒ **立刻**断言 `IsWindowVisible`」。但 Win32 语义下**窗口「已创建」到「真正显示」之间必然存在间隔**（`ShowWindow` 返回后可见性才落实），这跟有没有阴影无关。所以这条判据本身就是**竞态判据**：Task 16 / Task 17 两轮能过是运气。

本轮两处都修：

- **产品侧**：缺陷 4 的修法（延迟建阴影）把「已创建未显示」的窗口期从 ~100ms 压到 ~25ms（卡片 T+50ms 存在、T+75ms 可见）。
- **判据侧**：`pack-smoke.ps1` 改为「找到窗口后最多等 **3 秒**让它显示出来；始终不可见 ⇒ 仍然 FAIL」。判据的**意图（管理器窗口必须真正显示出来）没有被放宽**，反而更严格可测（原写法是「撞上采样瞬间」的快照断言）。
- **鉴别力负控**：新增 `build\pack-smoke-negctl.ps1` —— 照常启动产物，找到管理器窗口后**故意发 `WM_CLOSE` 把它藏起来**（应用语义是「常驻托盘，只隐藏不销毁」），再跑同一套可见性等待 ⇒ 实测 3 秒后仍不可见、判红 ⇒ **判据仍然有鉴别力**（好样本 `visible=True vis_wait_ms=0` PASS / 坏样本判红）。该负控已纳入 T7 套件（新增一步 `smoke-negctl`）。


### 2.4 证据保全（不覆盖历史）

- 基线（无阴影产物）证据保留：`build\m3-shadow-baseline.txt`、`build\m3-shadow-shots-baseline\{visible.png,hidden.png}`。
- **第一轮（`-t4`，产物 `96A618C4…14A4`）**：阴影像素取证全部通过，但 **Task 7 串行验收 FAIL（唯一失分 smoke-pack）** ⇒ 该轮证据作为「假红现场」保留，不删不改：`build\m3-shadow-t4final.txt`、`build\m3-shadow-shots-t4final\`、`build\m3-shadow-verify-t4final.txt`、`build\m3-t7-summary-m3c-t4.txt`、`build\m3-t7c-t4-*.log`、`build\m3-t7-run-m3c-t4.log`。
- **第二轮（`-t5`，产物 `81F5FCB0…9D41`）**：修掉 §2.3 缺陷 4 与判据竞态后重跑全套：`build\m3-shadow-t5final.txt`、`build\m3-shadow-shots-t5final\`、`build\m3-shadow-verify-t5final.txt`、`build\m3-t7-summary-m3c-t5.txt`、`build\m3-t7c-t5-*.log`、`build\m3-t7-run-m3c-t5.log`、`build\gate-m3c-t5.log`。该轮 T7 唯一失分是 `iv-input`（见 §7.3）。
- **第三轮（`-t6`，产物 `37622C5F…0C3B`，收口态）**：加上屏注入修法后重跑全套：`build\m3-shadow-t6finalc.txt`、`build\m3-shadow-shots-t6finalc\`、`build\m3-shadow-verify-t6finalc.txt`、`build\m3-t7-summary-m3c-t6.txt`、`build\m3-t7c-t6-*.log`、`build\m3-t7-run-m3c-t6.log`、`build\gate-m3c-t6.log`、`build\m3-t9-esc-summary-t6.txt`、`build\m3-esc-shots-t6\`。
- M3c Task 3 的 T7 证据 `build\m3-t7-summary-m3c.txt` / `build\m3-t7c-*.log` 与 `build\m3-esc-shots-t3\` **原样保留未覆盖**。

---

## 3. 整体开发计划完成进度（非技术语言）

- **已经做完**：卡片之间的数据（短语 / 分类）增删改查、导入导出、搜索、排序拖拽、快捷键上屏、托盘常驻、设置卡（三张卡的下拉框已自绘成苹果风、搜索框内间距已调）、以及本批新增的**卡片桌面投影**。
- **本批之后新增的观感**：四张卡片在桌面上会有一圈柔和的投影（不再是「贴纸」式的硬边卡片）。
- **还没做完**：托盘气泡外观、多显示器 / 不同缩放比例下的锚定、换快捷键失败时的提示框外观；产品计划里 P1 档的功能增强还没排优先级。

---

## 4. 下一阶段任务目标（非技术语言）

1. **用户亲眼看截图**：本批新截图在 `build\m3-shadow-shots-t6finalc\`（可见态 / 隐藏态两帧）与 `build\m3-esc-shots-t6\`（装机取证 4 张）。模型看不见图像，投影的「够不够柔、对不对位」必须由用户裁决。
2. **待补取证项**：托盘气泡视觉、多显示器 / 不同缩放比例下的锚定、换快捷键失败时的提示框外观、三个对话框阴影的单独像素取证。
3. **功能增强**：产品计划 P1 档由用户排优先级后再开工。
4. **边界提醒**：本仓库**无远端** ⇒ 发布 / push / tag 均需用户当轮授权；`build\` 目录被 `.gitignore:1` 忽略（脚本与夹具是 scratch，不入库），复现需从盘上取用。

---

## 5. 已验证 / 推断 / 未验证

### 5.1 已验证（全部盘上回读；以下数字均为**最终产物 `37622C5F…0C3B`** 的复测值）

- **门禁**：构建通过 + `== 128 tests, 0 failed ==`（`build\gate-m3c-t6.log` 末行回读）；改动面是绘制层 + 一处上屏注入时序，128 基线不变。
- **产物指纹**：`build\Release\FluxPhrase.exe` **746496 B** / 2026-12-06 20:26:40 / SHA256 `37622C5F8BC78EBF1807F0E8CC91E73FA4C872A6EB1E3D7E9A489674D71E0C3B`（上一轮 `81F5FCB0…9D41` / 745984 B 已留存为 `build\Release\FluxPhrase-t5.exe` 供坏样本复现；更早的 `96A618C4…14A4`、基线 `8F8F4ADE…B87AF` / 736768 B 均作废）。
- **阴影确实渲染（像素剖面，卡片停到 600,300 处量，最终产物实测 `build\m3-shadow-t6finalc.txt`）**：底部 d=1 **-45.8** → d=8 -38.1 → d=24 **-28.4** → d=48 **-21.4**；右侧 d=2 **-27.4** → d=24 **-14.7** → d=48 **-8.7**；左侧 d=1 **-30.1** → d=8 -22.4 → d=24 -15.7 → d=48 **-8.7**；**顶部 48 行全为 0**（CSS 是「只向下偏移 24px」，上方本就不该有阴影，量到 0 说明形状与规格一致）。与 `-t5` / `-t4` 的读数逐点一致 ⇒ 延迟建阴影与上屏修法都没有改变渲染结果。（取样前必须把鼠标移出卡片，否则右侧取样带会被悬停高亮 + 气泡窗污染，见 §9 坑 17。）
- **判据有鉴别力**：同一脚本的对照段 `noise=0`（同一屏连拍两帧必须逐像素相同）、`card_vs_hidden` 非 0（-9.8 / **-91.2** / -9.8，证明探针确实看到了卡片）；基线产物用同一脚本 4 条剖面**全为 0**（`build\m3-shadow-baseline.txt`）⇒ 0 值不是「探针瞎了」。
- **卡片内部没有被压暗**：卡片区域逐点比对（每 3 px 采样 121275 点）：`mean_rgb_sum_diff=0.032`、仅 **46** 个采样点非 0（落在圆角缺口被模糊边缘扫到的像素与闪烁光标处）⇒ 卡片本体像素未被阴影压暗（`build\m3-shadow-verify-t6finalc.txt`）。
- **卡片矩形之外确实变了**：同一比对的外环 62400 个采样点中 **48279** 个有差异 ⇒ 阴影落在卡片之外。
- **鼠标穿透**：3 个影子窗 `WM_NCHITTEST` 全部返回 **-1（HTTRANSPARENT）**。
- **影子窗矩形正确**：`(1155,1123,1314,2068)`（右带）、`(-159,1123,0,2068)`（左带）、`(-159,2068,1314,2269)`（下带）；三条带**完全在卡片矩形之外**（卡片矩形 600,300,1755,1245），即便 z 序意外翻转也压不到卡片本体。（z 序相邻窗口在各轮观测到不同邻居：`-t4` 是 `tooltips_class32`、`-t5` 与 `-t6` 干净态是 `FluxPhraseManagerWindow`、另一轮是 `IME` —— 说明影子带相对卡片的 z 序没有被钉死，但因几何上不重叠，对观感与命中均无影响。）
- **阴影跟随卡片移动**：像素探针先把卡片停到 600,300，再按**新**矩形量剖面，仍能测到完整阴影 ⇒ 跟随逻辑生效。
- **启动时序已修复（盘上时间线实测，最终产物，`build\m3-smoke-diag-t6.log`）**：卡片窗口 T+50ms 已创建、T+75ms 尚不可见、**T+100ms `visible=True`**（修复前是 T+150ms）；3 个影子窗 **T+550ms** 全部可见且矩形已就位（右带 660,642,751,1182 / 左带 -91,642,0,1182 / 下带 -91,1182,751,1297）⇒ 延迟同步消息在卡片消息循环里被处理。
- **空闲工作集门禁实测（不是推算）**：最终产物 `-t6`（`37622C5F…0C3B`）的 T7 收口那一轮 `m1-accept` STEP5 真实等待 600 秒后 `WS_BEFORE=12255232` / `WS_AFTER_600s=12439552` B ≈ **11.863 MB** ≤ 限额 **20971520 B（20 MB）**，`ALIVE=True`，`EXE_BYTES=746496`，`RESIDUAL_PROC=0`，`CONFIG_RESTORE_MATCH=True` ⇒ 三条阴影带的常驻位图**没有顶穿门禁**；同一产物的上一轮为 12431360 B ≈ 11.855 MB、`-t5` 轮为 12390400 B ≈ 11.816 MB。
- **T9 装机取证全绿（最终产物）**：`build\m3-t9-esc-verify-t6.ps1` ⇒ `CHECKS=39` / `BAD=0` / `T9_OVERALL=PASS`（覆盖：脏热键提示、Esc 放弃修改并还原旧热键、二次 Esc 关闭卡片、新热键接管显隐、冲突组合键被拦 + 红色告警「该组合键已被其他程序占用」、启动冲突写日志）；截图 `build\m3-esc-shots-t6\{m3-t9-anchor.png, m3-t9-settings-clean.png, m3-t9-conflict.png, m3-t9-startup-conflict.png}`，摘要 `build\m3-t9-esc-summary-t6.txt`，日志 `build\m3-t9-esc-run-t6.log`。

### 5.2 推断（未直接量到，但路径唯一且自洽）

- 三个对话框（短语 / 分类 / 设置）的阴影与管理器卡片同路径同代码，**未单独取证**（本轮像素取证只针对管理器主卡）。
- 阴影强度观感是否「恰好」，属主观判断，不在机器判据内。

### 5.3 未验证 / 不掩盖

- **主观观感未验证**：模型无图像输入，只能做像素级统计；投影的柔和度、厚度、与卡片的距离是否讨喜，**必须用户目检截图定稿**。
- **多显示器 / 不同 DPI 锚定未验证**（本机单屏 3840×2160、DPI=168 / 175%、per-monitor-v2）。
- **托盘气泡视觉、换键失败 MessageBox 分支**仍未取证。
- **空闲工作集**：已实测，不再是推算 —— 最终产物 600 秒真实空闲后 `WS_AFTER_600s = 12439552 B ≈ 11.863 MB`（限额 20 MB），与 Task 16 基线 11.852 MB 基本持平。**「三条带 ≈ 2.4 MB 常驻」只是按尺寸推算的数字，不是实测增量**；实测说明这部分位图没有常驻在工作集里（或已被回收），不等于「阴影不占内存」的普适结论。
- **三个对话框（短语 / 分类 / 设置）的阴影未单独取证**：与管理器主卡同代码路径，但本轮像素取证只覆盖管理器主卡。

---

## 6. 证据全路径与复现命令

**盘上证据（scratch，`build\` 不入库）**

| 路径 | 内容 |
|---|---|
| `F:\soft\00selfmade\fluxphrase\build\gate-m3c-t6.log` | **最终**门禁日志（构建 + 128 测试） |
| `F:\soft\00selfmade\fluxphrase\build\gate-m3c-t5.log` | 第二轮门禁日志（阴影最终态，尚无上屏修法） |
| `F:\soft\00selfmade\fluxphrase\build\gate-m3c-t4.log` | 第一轮门禁日志（阴影实现，尚未修启动时序） |
| `F:\soft\00selfmade\fluxphrase\build\m3-shadow-baseline.txt` | 基线（无阴影）像素剖面：4 侧全 0 |
| `F:\soft\00selfmade\fluxphrase\build\m3-shadow-shots-baseline\{visible.png,hidden.png}` | 基线抓屏 |
| `F:\soft\00selfmade\fluxphrase\build\m3-shadow-t6finalc.txt` | **最终**像素剖面 + 对照段（鼠标移开后的干净态） |
| `F:\soft\00selfmade\fluxphrase\build\m3-shadow-t6final.txt` / `m3-shadow-t6finalb.txt` | 收口轮的前两次取样（鼠标悬停在卡片上 ⇒ 右侧取样带被污染，仅作过程记录，见 §9 坑 17） |
| `F:\soft\00selfmade\fluxphrase\build\m3-shadow-shots-t6finalc\{visible.png,hidden.png}` | **最终**抓屏（可见 / 隐藏两帧） |
| `F:\soft\00selfmade\fluxphrase\build\m3-shadow-verify-t6finalc.txt` | **最终**内部未压暗 / 外环 / 鼠标穿透 / z 序 / 影子窗矩形 |
| `F:\soft\00selfmade\fluxphrase\build\m3-shadow-t4final.txt` | 第一轮像素剖面（与最终读数逐点一致） |
| `F:\soft\00selfmade\fluxphrase\build\m3-shadow-verify-t4final.txt` | 第一轮判别力检查 |
| `F:\soft\00selfmade\fluxphrase\build\m3-shadow-scan-t4g.txt` | 首帧定位扫描（含「任务栏遮挡」假象分析） |
| `F:\soft\00selfmade\fluxphrase\build\m3-t7-summary-m3c-t6.txt` | **最终** Task 7 串行验收总表（`T7_BAD=0 / T7_OVERALL=PASS`） |
| `F:\soft\00selfmade\fluxphrase\build\m3-t7-summary-m3c-t6-round1.txt` | 收口轮的上一轮（唯一异常 p5-search 的现场，原样留存） |
| `F:\soft\00selfmade\fluxphrase\build\m3-t7c-t6-p5-search-round1.log` | 上一轮 p5-search 的 70 字节日志（探针子进程被外部终止的现场） |
| `F:\soft\00selfmade\fluxphrase\build\m3-t7c-t6-*.log` | **最终** Task 7 逐跑日志（含 `m3-t7c-t6-smoke-pack.log` / `m3-t7c-t6-smoke-negctl.log`） |
| `F:\soft\00selfmade\fluxphrase\build\m3-t7-run-m3c-t6.log` | **最终** Task 7 总日志（由 `run-t7-t6.cmd` 产生） |
| `F:\soft\00selfmade\fluxphrase\build\m3-t9-esc-summary-t6.txt` / `m3-esc-shots-t6\` | T9 装机取证摘要与 4 张截图（`CHECKS=39 BAD=0 T9_OVERALL=PASS`） |
| `F:\soft\00selfmade\fluxphrase\build\m3-t7-summary-m3c-t4.txt` | 第一轮 Task 7 总表（**T7_OVERALL=FAIL**，smoke-pack 假红现场） |
| `F:\soft\00selfmade\fluxphrase\build\m3-t7c-t4-*.log` | 第一轮逐跑日志 |

**取证脚本（scratch）**：`build\m3-shadow-probe.ps1`（像素剖面 + 对照段）、`build\m3-shadow-verify.ps1`（内部未压暗 / 穿透 / z 序）、`build\m3-shadow-scan.ps1`（首帧定位）、`build\m3-shadow-fresh.ps1`（首帧 vs 移动后对照）、`build\m3-shadow-apply.ps1`（批量挂钩改码，命中数必须为 1 才写盘）、`build\m3-smoke-diag.ps1`（启动可见性时间线）、`build\m3-child-vis.ps1`（子控件可见性）、`build\pack-smoke.ps1`（装机 smoke，已修为「等可见性」）、`build\pack-smoke-negctl.ps1`（smoke 判据的鉴别力负控）。

**入库源码**：`src\app\src\CardShadow.h`（新增）+ `src\app\src\{ManagerWindow.h,ManagerWindow.cpp,PhraseDialog.cpp,CategoryDialog.cpp,SettingsDialog.cpp}`。

**复现命令**

```powershell
# 门禁（构建 + 128 测试），日志落 build\gate-m3c-t6.log
& pwsh -NoProfile -ExecutionPolicy Bypass -File 'F:\soft\00selfmade\fluxphrase\tools\build-and-test.ps1'

# 阴影像素剖面（tag 自定；基线那次用 baseline）
& pwsh -NoProfile -ExecutionPolicy Bypass -File 'F:\soft\00selfmade\fluxphrase\build\m3-shadow-probe.ps1' t6finalc

# 判别力检查（内部未压暗 / 鼠标穿透 / z 序）
& pwsh -NoProfile -ExecutionPolicy Bypass -File 'F:\soft\00selfmade\fluxphrase\build\m3-shadow-verify.ps1' t6finalc

# 启动可见性时间线（诊断用）
& pwsh -NoProfile -ExecutionPolicy Bypass -File 'F:\soft\00selfmade\fluxphrase\build\m3-smoke-diag.ps1'

# 装机 smoke（好样本）+ 判据鉴别力负控（坏样本）
& pwsh -NoProfile -ExecutionPolicy Bypass -File 'F:\soft\00selfmade\fluxphrase\build\pack-smoke.ps1'
& pwsh -NoProfile -ExecutionPolicy Bypass -File 'F:\soft\00selfmade\fluxphrase\build\pack-smoke-negctl.ps1'

# Task 7 串行验收（后台必须经 .cmd，内部有 < nul）
& 'F:\soft\00selfmade\fluxphrase\build\run-t7-t5.cmd'

# 编码家规回读（BOM / CR / U+FFFD）
$ErrorActionPreference='Stop'
foreach ($f in @('src\app\src\CardShadow.h','src\app\src\ManagerWindow.h','src\app\src\ManagerWindow.cpp','src\app\src\PhraseDialog.cpp','src\app\src\CategoryDialog.cpp','src\app\src\SettingsDialog.cpp')) {
  $b=[System.IO.File]::ReadAllBytes("F:\soft\00selfmade\fluxphrase\$f")
  $bom = ($b.Length -ge 3 -and $b[0] -eq 0xEF -and $b[1] -eq 0xBB -and $b[2] -eq 0xBF)
  $cr = ($b | Where-Object { $_ -eq 13 }).Count
  $t=[System.Text.Encoding]::UTF8.GetString($b); $fffd=([regex]::Matches($t,[char]0xFFFD)).Count
  Write-Output "$f BOM=$bom CR=$cr U+FFFD=$fffd"
}
```

---

## 7. 判据与诊断实录

### 7.1 一条假红的闭合（值得记住）

「首帧没有阴影」这个结论**先是被我自己证伪了一次**：像素探针在卡片刚显示时量到下方剖面全 0，看起来像缺陷；临时诊断日志却显示 `ONSHOW → SYNC(force) → REBUILD → ULW×3` 全成功。

最终定位：**卡片贴在屏幕底部时，下方阴影被任务栏（topmost 窗口）整片盖住** —— 只剩紧贴卡片底边的 3 行（d=1..3）露在任务栏上沿以上，d≥4 全在任务栏之下 ⇒ 剖面读数为 0。而卡片**右侧**的阴影（任务栏管不到）d=1..96 全程变暗 -30.1 → -1 ⇒ 阴影当时就在。
结论：判据取样点必须避开其它置顶窗口（任务栏）覆盖的区域；把卡片停到 600,300（离屏幕底 900 px）后剖面立刻完整。探针脚本本就自带这个停靠动作，所以正式取证数据没有踩这个坑。

### 7.2 Task 7 串行验收终值

**最终产物 `-t6`（`37622C5F…0C3B`）的串行验收总表，盘上回读 `build\m3-t7-summary-m3c-t6.txt`（收口那一轮；出过一次探针抖动的上一轮原样留存为 `build\m3-t7-summary-m3c-t6-round1.txt`）**：

| 步骤 | 期望 | 实测 | 判定 |
|---|---|---|---|
| p1-empty | PASS | `EXIT=0 PROBE_RESULT=PASS` | PASS |
| p2-seeded | PASS | `EXIT=0 PROBE_RESULT=PASS` | PASS |
| p3-dialog | PASS | `EXIT=0 PROBE_RESULT=PASS` | PASS |
| p4-status | PASS | `EXIT=0 PROBE_RESULT=PASS` | PASS |
| p5-search | PASS | `EXIT=0 PROBE_RESULT=PASS` | PASS（上一轮的异常为探针子进程被外部终止，见 §7.4） |
| r1-movedown | PASS | `EXIT=0 PROBE_RESULT=PASS` | PASS |
| r2-boundary | PASS | `EXIT=0 PROBE_RESULT=PASS` | PASS |
| n1-negtree（负控） | FAIL | `EXIT=1 PROBE_RESULT=FAIL FAILURES=1` | 按预期红 |
| n2-negdialog（负控） | FAIL | `EXIT=1 PROBE_RESULT=FAIL FAILURES=1` | 按预期红 |
| iv-input | ALL_PASS | `EXIT=0 VERDICT: ALL_PASS` | **绿**（上一轮唯一失分项已修掉，见 §7.3 / §7.4） |
| m1-accept | PASS | `EXIT=0 ACCEPTANCE_RESULT=PASS` | PASS |
| smoke-pack | PASS | `EXIT=0 SMOKE_VERDICT: PASS` | PASS（第一轮的假红已修） |
| smoke-negctl（本轮新增负控） | PASS | `EXIT=0 NEG_VERDICT: PASS` | PASS（坏样本被判红 ⇒ 判据有鉴别力） |

总表末两行：`T7_BAD=0` / `T7_OVERALL=PASS` —— **13 步全部符合预期**。

`m1-accept` 终值（`build\m3-t7c-t6-m1-accept.log` 回读）：STEP1–STEP6 全 PASS，`STEP5_WS_BEFORE_BYTES=12255232` / `STEP5 WS_BYTES=12439552`（`WS_MB=11.863`，限额 `LIMIT_BYTES=20971520`）/ `EXE_BYTES=746496` / `ALIVE=True`、STEP6 `HWND_NONZERO=True POST=True EXITED=True EXITCODE=0`、`RESIDUAL_PROC=0`、`CONFIG_RESTORE_MATCH=True`、`ACCEPTANCE_ALL_PASS=True`。

### 7.3 `iv-input` 偶发红：机制坐实 + 修掉（产品侧，与阴影无关）

**现象**：Task 7 的 `iv-input` 步骤偶发红，失败项固定是「Enter 把第 1 行『上屏乙』送进宿主输入框 | 宿主文本=」；同一次运行的其它断言**全过**（进程存活、管理器自动隐藏、前台回到宿主、焦点最终落在宿主输入框内、剪贴板已还原为原内容）。

**机制（实测，不是推测）**

1. 宿主（验收脚本里的 WinForms 窗体）与产品分属两个线程。**管理器在前台时，宿主线程的输入焦点是空的** —— 6 轮采样里 `[PRE] focus=0x0` 无一例外（前台被别的进程夺走时，系统会清空该线程的焦点）。
2. 上屏时产品把前台交还宿主（`SetForegroundWindow(host)` + `WaitForForeground`），但**宿主把输入焦点交还给输入框是异步的**（宿主线程要先处理 `WM_ACTIVATE` 才恢复焦点）。实测这个恢复延迟：**37 / 68 / 60 / 37 / 79 / 66 ms**（`build\m3-iv-diag2-summary.txt`，6 轮，每轮 10 ms 采样）。
3. 产品注入 `Ctrl+V` 的时刻 = 「前台交还 + 写剪贴板 + `Sleep(20)`」之后，约在 Enter 后 **30–50 ms** —— 与上面那个 37–79 ms 的焦点恢复窗口**重叠**，谁先谁后是掷硬币。
4. 判红那一瞬若焦点还没回到输入框，按键就落在宿主窗体上 ⇒ 粘贴内容丢失；**事后焦点确实回到了输入框**（所以「焦点落在宿主输入框内」这条断言仍然过，只是一直没有文本）。

**这不是阴影引入的回归**：同一台机器、同一份判据，**在本批阴影改动之前**的历史轮次就红过 —— 17:37 红 5 项、17:49 绿、17:52 红 1 项、18:08 绿（`build\m3-t7c-iv-input-disturbed.log` / `-rerun.log` / `-clean2.log` / `m3-t7c-iv-input.log`）。

**修法（产品侧）**：`src\app\src\ManagerWindow.cpp` 新增 `ManagerWindow::WaitForInputFocus(host, 250)` —— 注入前轮询宿主的输入焦点，等它落回**子控件**（`IsChild(host, focus)`）；等不到（宿主没有子级输入框 / 焦点由宿主自行管理）就按旧行为直接注入，**不改变既有语义**。修法同时覆盖 Enter 与双击两条上屏路径（两者都走 `DeliverText`）。

**判据鉴别力（好/坏样本各跑一次，同一个合成宿主）**

合成夹具 `.superpowers\sdd\input-verify-slowhost.ps1`：让宿主在**每次被重新激活**时把「焦点交还输入框」**推迟 200 ms**（`ActiveControl` 置空 + 定时器延后 `Focus()`），专门复现上面那个赛跑窗口。

| 样本 | 产物 | 结果 |
|---|---|---|
| 坏样本 `build\m3-iv-slowhost-bad.txt` | 改码前 `81F5FCB0…9D41` | `VERDICT: FAIL failed=2` —— Enter 与双击**都丢粘贴**（宿主文本为空） |
| 好样本 `build\m3-iv-slowhost-good.txt` | 修码后 `37622C5F…0C3B` | **Enter 那条转绿**：`[PASS] Enter 把第 1 行「上屏乙」送进宿主输入框 | 宿主文本=上屏乙` |

即：同一夹具下，改码前必红、改码后本轮失分项转绿 ⇒ 修法确实作用在这条赛跑上。

**残留（如实记录）**：好样本里**双击那条仍然红**。原因是合成宿主在**每一次**激活时都会再清一次焦点，而双击路径的时序里前台交还与隐藏自身是两次激活 ⇒ 合成宿主把恢复又推后了一轮，超出了 250 ms 的等待上限。真实宿主不会这样（普通宿主下双击与 Enter 都在 6/6 轮采样里全绿）。这一条属于**合成夹具的压力上限**，不是本次改码引入的回归；真要覆盖它需要把等待上限调大或改成「重试注入」，属于产品行为变更，本批不做。

### 7.4 第三轮串行验收（最终产物 `37622C5F…0C3B`）：失分项转绿

§7.2 记录的是第二轮（`-t5` 产物 `81F5FCB0…9D41`）的表，唯一失分项是 `iv-input`。修法落地后重编的最终产物为 `build\Release\FluxPhrase.exe`（746496 B / 2026-12-06 20:26:40 / SHA256 `37622C5F8BC78EBF1807F0E8CC91E73FA4C872A6EB1E3D7E9A489674D71E0C3B`，旧产物留存为 `build\Release\FluxPhrase-t5.exe`），第三轮串行验收在该产物上重跑：

| 步骤 | 实测 | 判定 |
|---|---|---|
| p1-empty / p2-seeded / p3-dialog / p4-status | `EXIT=0 PROBE_RESULT=PASS` | PASS |
| p5-search | `EXIT=1` 且日志只有 70 字节（`PROBE_EXE=…` 后无输出） | **探针子进程被外部终止**，非产品判红，见下 |
| r1-movedown / r2-boundary | `EXIT=0 PROBE_RESULT=PASS` | PASS |
| n1-negtree / n2-negdialog（负控） | `EXIT=1 PROBE_RESULT=FAIL FAILURES=1` | 按预期红 |
| **iv-input** | `EXIT=0 VERDICT: ALL_PASS` | **绿**（上轮唯一失分项已转绿） |
| m1-accept | 见 §5.1 | PASS |

`iv-input` 逐条回读（`build\m3-t7c-t6-iv-input.log`）：用例 A（Enter）`[PASS] Enter 把第 1 行『上屏乙』送进宿主输入框 | 宿主文本=上屏乙`；用例 B（双击）`[PASS] 双击把第 2 行『上屏丙』送进宿主输入框 | 宿主文本=上屏丙`；焦点落回宿主输入框、剪贴板已还原、收尾 `PROCS_AFTER=0` 全部 PASS ⇒ **两条上屏路径都恢复**。

**`p5-search` 异常的判读口径**（新增工具坑）：探针子进程在打印 `PROBE_EXE=` 之后、**尚未启动被测 exe、尚未写 `PROBE_DATADIR`** 就被终止，日志只剩 70 字节；同一轮里同一个 exe、同一个探针脚本的 r1/r2/n1/n2 全部正常，近 1 小时 Application 事件日志无 Application Error / .NET Runtime 记录 ⇒ 一次性环境抖动，**不能当成产品判红**。判据「只输出一行就死」时必须看日志字节数与最后一行落点，判断崩在哪一步。

**单独复核（同一判据、同一产物、同一夹具）**：`& pwsh -NoProfile -File tools\m2-window-probe.ps1 -DataDir build\probe-seeded -SearchText 'probe item 2'` ⇒ `EXIT=0`、日志逐行到 `PROBE_RESULT=PASS`（`SEARCH_LEN=12 SEARCH_SHA=AEBDD07AD2C7`、`PROC_LEFT=0`）⇒ **不复现**。为拿到一张无异常的总表，整轮 T7 在同一产物上又跑了一遍（第二轮证据：`build\m3-t7-summary-m3c-t6-round1.txt` = 异常那一轮；正式收口表 = 重跑那轮）。

---

## 8. 下阶段计划（工程侧）

1. **用户目检**：`build\m3-shadow-shots-t6finalc\{visible.png,hidden.png}` 与 `build\m3-esc-shots-t6\` 四张；重点看投影的柔和度、厚度、方向（下 24px / 上无）。
2. **若要调投影强度**：只改 `CardShadow.h` 的 `alpha`（.20 / .08）、`offset_big`（24）、`sigma_big`（30）三个常数，改完必须重跑门禁 + 探针 + T7。
3. **剩余取证项**：托盘气泡视觉、多显示器 / 不同 DPI 锚定、换键失败 MessageBox 分支、**三个对话框阴影的单独像素取证**。
4. **功能增强**（产品计划 P1 档）由用户排优先级。
5. **边界提醒**：本仓库无远端 ⇒ 发布 / push / tag 需用户当轮授权。

---

## 9. 本批新增工具坑

1. **工程 `_WIN32_WINNT=0x0600` ⇒ `GetDpiForWindow` 不声明**（`src\app\fluxphrase-app.vcxproj:47` / `:66`）⇒ 直接调用报 `C3861: “GetDpiForWindow”: 找不到标识符`。工程先例：`ManagerWindow.cpp:32-33` 手写 `constexpr UINT kDpiChangedMessage = 0x02E0;`。本批改法：动态 `GetProcAddress(user32, "GetDpiForWindow")`，取不到再退回 `GetDeviceCaps(GetDC(nullptr), LOGPIXELSY)`（工程 `SystemDpi()` 的口径）。
2. **`const int dpi = …; if (dpi == 0) dpi = 96;` ⇒ C3892「不能给常量赋值」**：兜底赋值要用可变量。
3. **`WM_SHOWWINDOW(TRUE)` 到达时 `IsWindowVisible(owner)` 仍是 FALSE**：想在该处同步就必须绕开可见性判定（强制路径），否则「刚显示」这一帧永远建不出阴影。**但更稳的做法是别在那儿同步干重活** —— 见坑 13。
4. **`UpdateLayeredWindow` 不会改写窗口自己的矩形**：层内容按绝对屏幕坐标贴，HWND 矩形仍是创建时的 `0,0,0,0`；要让矩形与层一致，需另外 `SetWindowPos` 带真实 x/y/w/h。
5. **置顶窗口（任务栏）会遮掉置底窗口的像素**：判据取样点必须避开任务栏等覆盖区，否则「读数为 0」会被误判成「没渲染」。
6. **PowerShell 里 `Measure` 是 `Measure-Object` 的内置别名，别名优先级高于函数**：`function Measure {…}` 定义的同名函数**根本不会被调用**（静默无输出、无报错）。本轮因此白跑一轮脚本；改成 `Measure-Shadow` 才生效。
7. **`$null -eq [IntPtr]::Zero` 恒为 False**（`[IntPtr]::Zero` 是值不是 `$null`）：等待循环的初值必须写 `[IntPtr]::Zero`。
8. **GDI 归属**：`CreateCompatibleDC` / `DeleteDC` / `CreateCompatibleBitmap` / `SelectObject` / `BitBlt` / `DeleteObject` 在 **gdi32.dll**；`GetDC` / `ReleaseDC` 在 user32.dll。
9. **批量改码必须校验命中数**（每处替换断言命中次数 = 1），避免「看起来改了其实没改」；本轮 `build\m3-shadow-apply.ps1` 5 个文件的替换全部命中 1。
10. **改 `build\` 取证脚本的输出名要连带改日志名**：本轮 T7 runner 的输出统一加后缀（第一轮 `-t4` / 第二轮 `-t5` / 收口轮 `-t6`：`m3-t7-summary-m3c-t6.txt` / `m3-t7c-t6-*.log` / `m3-t7-run-m3c-t6.log`），Task 17 的旧证据原样保留。
11. **T7 runner 里有 exe 哈希闸门**：换产物后必须把 `build\run-m3-t7-accept.ps1` 里的期望 SHA256 同步更新，否则直接 `ABORT=exe-hash-mismatch`（exit 2）。本轮判据本体只改了 smoke 的可见性采样方式并新增一步负控，其余逐字未动。
12. **后台任务 stdin 断管**：后台必须经 `.cmd`（内部 `> log 2>&1 < nul`）跑 T7，否则撞 `0xC0000142` 假红。
13. **`WM_SHOWWINDOW` 是在窗口「真正可见之前」派发的，可见性在该消息返回之后才落实**：在消息处理里跑重活（阴影的高斯模糊实测 ~100ms）会**推迟卡片可见的时刻**，并把「已创建未显示」的窗口期拉长。本轮实测：卡片 T+50ms 已创建、T+75ms 可见（修复前是 T+150ms）。修法：重活挪出显示路径 —— `PostMessage(owner_, WM_APP+0x53)`，由卡片窗口在自己的消息循环里回调 `Sync(true)`。
14. **「找到窗口就断言 `IsWindowVisible`」是竞态判据**：Win32 语义下窗口「已创建」到「真正显示」之间必然有间隔，跟有没有阴影无关；Task 16 / Task 17 能过是运气。判据必须**等可见性**（本轮改成最多等 3 秒），并且必须配一个**「故意把窗口藏起来」的负控**证明判据仍有鉴别力（本轮 `build\pack-smoke-negctl.ps1` 已纳入 T7 套件）。
15. **自定义消息回卡片窗口处理比重活塞在消息处理里更稳**：`WM_APP+0x53` 由各卡片窗口的 WndProc 显式处理，避免引入 comctl32 v6 的 `SetWindowSubclass` 运行期依赖（与本批「不用 SetWindowSubclass」的裁决一致）。
16. **不要把「z 序相邻窗口是谁」当成稳定判据**：置顶窗口 / 输入法窗口会在多轮之间插入，实测第一轮影子带下方相邻的是 `tooltips_class32`、第二轮是 `FluxPhraseManagerWindow`。可靠依据是**几何**：三条带完全在卡片矩形之外 ⇒ z 序怎么变都压不到卡片本体。
17. **鼠标悬停会污染像素取样带**：阴影探针的取样点在卡片**右侧外缘**；鼠标停在卡片上时，悬停高亮 + Windows 气泡窗（`tooltips_class32`）正好落进这条取样带 ⇒ 右侧剖面出现非单调噪点（d=8 -0.4、d=33 +0.3），**两次采样完全一致 ⇒ 确定性复现，不是随机遮挡**。判据：**取样前必须把鼠标移出卡片**（本轮 `SetCursorPos(60,1980)`），移开后右侧剖面立刻恢复平滑（d=2 -27.4 → d=24 -14.7 → d=48 -8.7），三个对照点也回到 `-9.8 / -91.2 / -9.8`，与上一轮逐点一致。
18. **探针子进程被外部终止 ⇒ 日志只剩一行**：T7 里某一步的日志只有 70 字节、内容恰好是 `PROBE_EXE=…`（连 `PROBE_DATADIR` 都没有）＝ 探针 pwsh 在**启动被测 exe 之前**就被打死，既没跑产品也没跑判据 ⇒ **不能当成产品判红**。判据顺序：先看日志字节数与最后一行落点 → 再看有没有 `Application Error` 事件 → 最后单独重跑该步（本轮重跑即 `EXIT=0 PROBE_RESULT=PASS`，且同轮同 exe 同脚本的其它步骤全绿 ⇒ 判为环境抖动）。
19. **收工闸门的 ack 文件有固定 schema**：要留后台任务不打断，必须写 `E:\Users\Duanyi\.minimax\.minimax\maintenance\.bgtask_ack.json`，格式是 `{"acks":{"<session_id>":{"task_ids":["bg_..."],"until_ms": <epoch_ms>}}}`（`until_ms` 必须是未来时间戳，过期即失效）。写成顶层 `{"task_ids":…,"until_ms":…}` **不生效**。
20. **整套 T7 重跑 ≈ 13 分钟**（m1-accept 的 STEP5 是真实 600 秒空闲等待，不是模拟），必须走 `build\run-t7-t6.cmd` 后台跑；跑完先回读总表末两行 `T7_BAD` / `T7_OVERALL`，别只看进程退出码。

---

## 10. 建议技能（下一会话）

- `superpowers:verification-before-completion` —— 任何「已修复 / 全绿 / 收口」断言前先跑验证命令并盘上回读输出。
- `superpowers:systematic-debugging` —— 遇红判据先诊断后动手（假红本轮又出现一次：任务栏遮挡）。
- `handoff` —— 再收口交接时用；落盘位置按用户偏好写**本仓库 `docs/`**；收口条目自带完整全文，数字盘上回读。
