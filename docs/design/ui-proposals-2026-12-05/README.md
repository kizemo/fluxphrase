# FluxPhrase 界面优化设计 · 5 套稿件供选择（2026-12-05）

> 本文件是「APP 界面优化设计」阶段的权威记录兼交接文档。新会话读本文件即可掌握背景、目标、进度、下一步与全部产物指针，无需回翻派工书或对话摘要。台账数字一律以盘上回读为准。

## 1. 背景与目标

- M2 已收口：权威台账 `.superpowers\sdd\plan-m2-manager-window-2026-12-04\progress.md` §21.20（1688–1792 行）；交接 `docs\handoff-m2-2026-12-05.md`（274 行）。本地提交 `7fe3d82`（完整 `7fe3d822148cc8152d91261c37c06de16a9c89df`），分支 `m1-tray-config`，无远端。门禁 120 tests 0 failed、SMOKE PASS、减法裁决 diff +7/-30、双臂判别各预热+12 轮全绿、减法版累计 41 轮绿。
- 本阶段用户指令：调用 `/impeccable` 技能对 APP 界面做优化设计，产出 **5 套极简稿件供选择**。
- 硬性要求（用户原话归纳）：
  1. 包含 **分类、短语短句、编辑界面（含保存/取消按钮）、新建按钮、设置按钮**；
  2. **不要菜单栏**，尤其不要 Windows 风格蓝色顶部栏；**Esc 退出到任务栏托盘**；不需要右上角最小化/关闭等窗口按钮；
  3. **极简**，且必须含 **一版苹果风** 设计稿。
- 本轮性质：**纯设计**。不改 Win32 源码、不提交 git。稿件是视觉目标，不是实现承诺；落地路线（Win32 自绘 vs WebView2）待用户选定方向后另行评估。
- 产品真值：`FluxPhrase-Development-Plan.md`（用户草稿，untracked，只读别动）。

## 2. 产物清单（盘上回读，2026-12-05）

目录：`F:\soft\00selfmade\fluxphrase\docs\design\ui-proposals-2026-12-05\`

| 文件 | 字节 | SHA256 |
|---|---|---|
| a-cupertino.html | 9609 | D5FBADD92A25000C524C50FDE4C670B999500D966AAD79DBFDBB0DA5FEBFC9D7 |
| b-swiss.html | 9637 | FBE4E6562B8E7DAED090BE3FDD75363E8281989AF417890F0E836A796E9476E0 |
| c-graphite.html | 9630 | 1E642932A3079B7ECFDF113F81439C5DA146CF26EDC668C1B6F318CFACAD81A2 |
| d-zen.html | 10180 | 60263CC058A0E09AEDE122D70E7061B377AE4A95B5638EEAC58B9D71BCCCC3EF |
| e-palette.html | 9930 | D8579A765BBA562BAF9A69919C7D0781A23C2C42F1CD2E663B8F57C8E324229F |
| index.html（画廊） | 5023 | 21F78ADFD119F53D1444DAC779CE71D6222377870386F79DEBC38784D8BB632F |
| shots\a-cupertino.png | 244146 | 8F1B47E65D69C07FD144B90A406AE6C086DD0E0966F05C7416696DCBEB205833 |
| shots\b-swiss.png | 59324 | A899F532FC8415D7C98D0A9D212CE9663FD157CF90E4E6C76B04163320DDE964 |
| shots\c-graphite.png | 258608 | 9DDCBEF7C0F906DA7ABED5BEF02CB36B630BE95A6CD7D63B9BB182F8BAE214BC |
| shots\d-zen.png | 173695 | 9AEB8E6DE8D9025817FF64F9F3707CEB7FB6DD98BD7CC95D5A8FD2E033BDA7B7 |
| shots\e-palette.png | 453608 | 0A28572356AA0BB5D27267630DA65473F6AC8DF59F2A5B5CA30B918BD1284595 |
| shots\contact-sheet.png | 562905 | 26C40BEDBC4CB2D25C13FFBD446CFB0025F15C8968AC0A5FDE94A08EAEC6803E |

每稿 HTML 为 1440×810 自包含静态稿，同屏展示「主界面 + 编辑界面」两状态。画廊 `index.html` 引用 `shots/*.png` 并链接 5 稿。拼版 `contact-sheet.png` 为 1476×1335（2 列×3 行，720×405 半尺 tiles + A–E 标签，第 6 格为共同要求文字说明）。

## 3. 五套方向说明

| 稿 | 方向 | 气质与关键规格 | 适合场景 |
|---|---|---|---|
| **A** | Cupertino 苹果风 | 窗 780×540 圆角 12，底 `#F5F5F7`，侧栏 `#ECECF1` 宽 190，选中蓝 `#0071E3`（白字 4.68:1），列表白底发丝线 `#F0F0F3`、选中 `#E8E8ED`，编辑卡 400×452 白底。系统感、克制、最贴合用户点名的「苹果风+极简」。 | 想要 macOS 原生观感、最低学习成本 |
| **B** | Swiss 瑞士网格 | 窗 800×540 直角 1.5px 黑边 `#111`，侧栏宽 200 编号 01–05，选中黑底白字，红 `#E30613`（白字 4.88:1）用于新建/保存，表格式行 1px 黑分隔，编辑卡 400×466。理性、秩序、强对比。 | 喜欢排版驱动、信息密度高、工具感强 |
| **C** | Graphite 石墨暗色 | 窗 780×540 圆角 10，底 `#1E1C1A` 边 `#322E2A`，侧栏 `#191715`，选中琥珀 tint `rgba(217,164,65,.13)`+字 `#E8BC63`，编辑卡 400×452 底 `#201E1B`，琥珀 `#D9A441` 配深字 `#201A0E`（≈7.6:1）。夜间长打字护眼、沉稳。 | 暗色偏好、长时间输入、低光环境 |
| **D** | Zen 禅意留白 | 窗 790×540 圆角 4，纸白 `#FBFBF9`（冷纸白非奶油），印章 28px「火」宋体，侧栏宽 196 行高 44，选中用 6px 朱砂方点（非彩色左条），短语宋体 15.5px，编辑区稿纸横线 `repeating-linear-gradient` 27/28px，保存按钮朱砂 `#B33A2B`（白字 5.9:1）似印章，编辑卡 400×470。东方留白、书写感。 | 想要安静、有文化辨识度、远离 AI 默认簇 |
| **E** | Palette 命令面板 | 主面板 700×492 磨砂玻璃圆角 14，chips 分类行，选中行白卡+⏎徽章（SVG corner-down-left），编辑卡 392×430 margin-top 62px 表第二层，保存墨色 `#1C1C1E`。壁纸用大半径 radial-gradient 预模糊，面板 `rgba(248,248,250,.82)` 兜底（不依赖 backdrop-filter 成败）。搜索即达、键盘优先。 | 短语工具「唤起→搜索→回车粘贴」的操作直觉 |

示例数据（5 稿一致，标注为示例）：分类侧栏 全部 24 / 客服话术 9 / 日常沟通 8 / 邮件模板 4 / 签名档 3；6 条真实感中文短语；搜索框；＋新建；设置齿轮（Feather settings SVG）；底部提示 ↑↓ / Enter / 双击 / Esc→托盘 / Alt+. 唤起。

## 4. 要求映射（5 稿均满足）

- 要求①：分类侧栏 ✓、短语列表 ✓、编辑界面含保存/取消 ✓、＋新建按钮 ✓、设置齿轮按钮 ✓。
- 要求②：无菜单栏 ✓、无 Windows 蓝色顶栏 ✓、无右上角最小化/关闭按钮 ✓、Esc→托盘（底部提示明示）✓。
- 要求③：极简 ✓；A 稿即苹果风 ✓。
- 共同交互约定：Esc 退出到托盘；Alt+. 唤起；↑↓ 选择；Enter/双击粘贴。

## 5. 验证方法与诚实边界

- **截图**：Edge headless 批量渲染，参数 `--headless=new --disable-gpu --no-first-run --no-default-browser-check --hide-scrollbars --force-device-scale-factor=1 --virtual-time-budget=4000 --user-data-dir=<独立临时目录> --window-size=1440,810 --screenshot=<png> <file:/// url>`。Edge 路径先试 `C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe` 再试 `C:\Program Files\...`。独立 user-data-dir 避免与用户已开 Edge 冲突。5 张单稿均断言 1440×810 通过；拼版用 System.Drawing HighQualityBicubic 缩放合成。
- **结构核验**：文件清单（字节+SHA256）已两次盘上回读一致；尺寸断言通过。
- **craft-floor 对比度裁决**（≥4.5:1）：A 白字填充蓝用 `#0071E3`（4.68:1）而非 `#007AFF`（4.0:1 不达标），`#007AFF` 仅用于光标等非文本；次级文字统一 `#6E6E73`。B 红 `#E30613` 白字 4.88:1。C 琥珀 `#D9A441` 配深字 `#201A0E`（≈7.6:1）、次级 `#A89E94`。D 朱砂 `#B33A2B` 白字 5.9:1、次级 `#6E6B63`。E 墨色 `#1C1C1E`、次级 `#55555A`。D 稿选中行已避开「彩色 border-left>1px」禁令，改纯底色+6px 朱砂方点；`.cat span` 由 `#8A877F`（对比不足）改 `#6E6B63`。D 稿刻意避开「奶油+衬线+陶土红」AI 默认簇：冷纸白非奶油、中文宋体非拉丁衬线、朱砂仅作印章点缀。
- **未做（诚实边界）**：本会话模型不支持图像输入，6 张读图均返回 "model does not support images"，**像素级视觉目检未由 Agent 完成**。稿件为确定性 CSS 的 headless 渲染，对比度/禁用模式已在编写期按 craft-floor 计算规避；最终视觉裁决交由用户阅图（contact-sheet 总览 + 5 张原尺寸单稿 + 画廊）。不声称「视觉验证通过」。

## 6. 进度与下一步

- **已完成**：6 HTML（5 稿+画廊）+ 6 PNG（5 单稿+拼版）落盘；结构核验与清单盘上回读；本 README。
- **待用户裁决**：从 A/B/C/D/E 中选定一套（或指定混合，如「A 的骨架 + E 的唤起逻辑」）。
- **选定后**：评估落地路线（Win32 自绘 vs WebView2），产出实现计划，推进 M3；台账与文档数字一律回读盘上产物核对后再写回。M2 台账 §21.20 不改写，本阶段记录以本 README 为准。
- **工具坑（本轮）**：① impeccable context 加载器（`E:\Users\Duanyi\.claude\skills\impeccable\scripts\impeccable.cmd context`，task `bg_b0c3498f-b9d0-452e-9bb8-d82cf802d46c`）两次 wait_ms=30000 均 0 字节，疑似首次运行下载二进制；已按技能 fallback 发声明并直接读项目上下文推进，**勿重复启动**。② 本会话模型无图像输入，读图被省略；视觉目检改由用户完成。③ Edge headless 截图一次成功，参数见 §5，勿改用 Chrome（用户偏好）。
- **已证伪勿走回头路（M2 遗留）**：捕获未交还≠激活失败（cap0=0）；GetAsyncKeyState 不反映本线程队列（坑32）；Copy-Item 旧 mtime 骗过 MSBuild（坑40）；环境红 fg=外部窗口 vs 真红 fg=NULL（坑41）。Plan B（GetGUIThreadInfo 直投 WM_PASTE）维持「仅真红 fg=NULL 再现时再议」。

## 7. 指针（全路径）

- 本阶段记录：`F:\soft\00selfmade\fluxphrase\docs\design\ui-proposals-2026-12-05\README.md`
- 画廊：`F:\soft\00selfmade\fluxphrase\docs\design\ui-proposals-2026-12-05\index.html`
- M2 交接：`F:\soft\00selfmade\fluxphrase\docs\handoff-m2-2026-12-05.md`
- M2 台账：`F:\soft\00selfmade\fluxphrase\.superpowers\sdd\plan-m2-manager-window-2026-12-04\progress.md`（§21.20 在 1688–1792 行）
- 产品真值：`F:\soft\00selfmade\fluxphrase\FluxPhrase-Development-Plan.md`（只读别动）
- M2 关键产物（已核实勿改）：`src\app\src\ManagerWindow.cpp` 56363 B SHA256 `25EE41088CFBF86F3EFAED0DCF1E20CAC237773DDC36C7DA3BA1102AF7DD8467`；`build\Release\FluxPhrase.exe` 678912 B `A19D2110F91BB07222446253A93339ECEC01D5E8ECBB9828249CFCBADF239729`；`build\subtract-evidence-21.20.tsv` 92 条 `578EE7C6836BFB4C32A09A52D1738E0CAAF0650AB68E35F609F0C391AF8BB698`。
