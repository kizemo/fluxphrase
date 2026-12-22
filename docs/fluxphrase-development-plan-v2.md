# FluxPhrase 开发计划 v2（细化版）

> 文档类型：项目规划 + 设计基线，可直接交给 AI Agent 启动开发
> 生成日期：2026-12-03
> 修订：2026-12-03 源码精读订正（phrases.yaml 字段实为 text+category、手写逐行解析器而非 yaml-cpp、AttachThreadInput 备选废弃、导入导出映射改按分类名；均为语言无关事实，C++ 路线不变。订正处见 §0 行7、§2 F5/F11/F15/F16、§3、§4、§6、§9-R1、§13-O1/O2）
> 取代：`F:\soft\00selfmade\fluxphrase\FluxPhrase-Development-Plan.md`（原稿保留作历史参考，冲突时以本版为准）
> 项目代号：FluxPhrase ｜ 仓库建议名：`flux-phrase` ｜ 工作目录：`F:\soft\00selfmade\fluxphrase`
> 定位：火流猩输入法（Fluxing）配套的**独立 Windows 短语悬浮调取工具**。全局热键唤起分类短语面板，挑选后上屏到当前焦点输入框。后台托盘常驻，不替换、不接管系统输入法。
> 参考源码仓库（**只读**）：`F:\soft\00selfmade\rime_claude\`（Fluxing = rime/weasel 的 C++ 二次开发分叉）

---

## 0. 本版相对原计划的关键变更（用户裁决记录，2026-12-03 问卷）

| # | 原计划表述 | 裁决后口径 | 依据 |
|---|---|---|---|
| 1 | 「Rust / C++」含糊二选一 | **C++ 原生（MSVC + Win32 + Direct2D）**，与 Fluxing 同栈 | 用户标准：内存/系统资源占用最小；C++ 与 Rust 并列最小，但 C++ 可复用 Fluxing 现成部件 |
| 2 | 「单数据源双向共享、一处修改两端生效」 | **格式兼容 + 各存一份 + 手动导入导出**；不做实时共享、不做文件锁/变更监听 | 用户问卷选定 |
| 3 | 面板位置未定义默认行为 | **固定位置弹出，可拖动，位置记忆** | 用户问卷选定 |
| 4 | 打包为独立 exe | **公开发布**：NSIS 安装包 + 可选绿色 exe；完整用户文档；更广兼容测试 | 用户问卷选定 |
| 5 | 「phrase-core 可直接提取」 | 实证：**不存在现成纯库**，短语逻辑分散在 `WeaselServer/PhrasesDialogIPC.cpp` 与 `FluxingPhrasesDialog/`，需拆解提取；但上屏注入器、前台捕获、UI 控件库均有现成实现 | 源码盘点，见 §2 |
| 6 | 未提及热键共存 | Fluxing 自身已用 `Alt+.` / `Alt+/` 触发其短语对话框，**必须设计共存策略并真机验证** | 源码盘点 G3 |
| 7 | 未提及数据模型差异 | Fluxing 短语条目为「文本+分类名」（text+category）两字段，**已有平铺单级分类，无排序/时间戳/层级/编码**；导入导出按分类名映射，导出有损需明示 | 源码精读订正（2026-12-03），见 §2 F5、§4 |

---

## 1. 项目概述

### 1.1 目标

- 本地维护、编辑、分类管理常用短语/短句（纯文本）。
- 全局快捷键默认 `Alt + .` 唤起悬浮短语面板；再按隐藏。
- 面板：左分类、右短语双栏 + 顶部搜索框；鼠标点击或 ↑↓ 导航 + Enter 上屏，ESC 关闭。
- 面板**不抢占输入焦点**，唤起过程不打断原有输入。
- 上屏双模式：剪贴板粘贴+还原（默认，兼容性优先）/ SendInput 逐字符模拟（可选）。
- 与 Fluxing **格式兼容**：双向手动导入导出 `phrases.yaml`，一套短语资产两处使用。
- 托盘常驻、单实例、开机自启（P1）。
- 资源占用最小化：原生编译、无运行时依赖、无浏览器内核（硬指标见 §8）。

### 1.2 非目标（边界，防范围蔓延）

- 不实现输入法编码/候选/输入引擎（保留在 Fluxing）。
- 首期仅 Windows（Win10 1809+ / Win11，x64）；不做跨平台。
- 不做云端同步、在线备份、实时文件共享。
- 不支持富文本、图片片段。
- 不做缩写自动展开式文本扩展器（区别于 Espanso / Beeftext）。
- **不修改 rime_claude 仓库任何文件**（该仓库有自己的维护链，本项目只读取、复制代码出来）。

### 1.3 与 Fluxing 自带短语对话框的关系（价值论证修订）

Fluxing 已有 `FluxingPhrasesDialog.exe`（独立进程短语对话框，热键 Alt+. / Alt+/）。FluxPhrase 的差异化价值：

1. **不依赖输入法状态**：Fluxing 的对话框服务于其输入法会话；FluxPhrase 是系统级常驻工具，无论当前使用什么输入法（甚至英文键盘布局）都能唤起。
2. **富分类管理**：Fluxing 短语已有平铺单级分类（text+category），但无排序、时间戳、层级、编码别名；FluxPhrase 提供拖拽排序、时间戳、层级分类（预留）、编码别名等富管理。
3. **独立分发**：不装 Fluxing 输入法的用户也能单独使用 FluxPhrase。
4. **资产互通**：手动导入导出让两边短语库互相补给。

> 结论修订：原计划「市面工具无法反向供给 Fluxing」的论证仍然成立，但「Fluxing 没有短语面板」的隐含假设不成立——本项目的必要性在于**系统级独立宿主 + 富分类管理 + 独立分发**，而非填补 Fluxing 的功能空白。

---

## 2. 已核实的事实基线（证据路径）

以下事实来自 2026-12-03 对 `F:\soft\00selfmade\rime_claude\` 的只读盘点。路径均相对该仓库根。

| # | 事实 | 证据位置 |
|---|---|---|
| F1 | Fluxing 是 rime/weasel（0.17.4 系）的 C++ 分叉；引擎 librime 为 submodule 不改；发布构建统一走 MSBuild | `Fluxing-二次开发内容清单.md` §0、§2 B2；`xmake.lua`、`build.bat` |
| F2 | 短语对话框独立进程已 ship：`FluxingPhrasesDialog.exe`，约 +2,471 行，spec 051，v0.19.0.52 | 清单 §2 G2；`FluxingPhrasesDialog/`（PhrasesDialog.cpp/.h、ModalChrome.cpp/.h、PipeClient.cpp/.h、main.cpp、vcxproj） |
| F3 | 触发热键 Alt+. / Alt+/ | 清单 §2 G3（PRD F5） |
| F4 | 短语数据文件 = 用户数据目录下 `phrases.yaml`（`WeaselUserDataPath() + L"\\phrases.yaml"`；用户数据目录已迁移至 `%AppData%\Fluxing`） | `WeaselServer/PhrasesDialogIPC.cpp:38-50`；清单 §2 A3 |
| F5 | 短语条目结构 `PipePhrase`：两个宽字符串字段 **text（文本）+ category（分类名，空=无分类）**；默认种子条目 `{L"你好", L""}`；**权威 schema 以 `LoadPhrasesFromYaml` / `SavePhrasesToYaml` 为准（手写逐行解析器），M0 第一步输出格式说明** | 结构体定义：`include\FluxingPipeProtocol.h:61-64`；种子条目：`WeaselServer/PhrasesDialogIPC.cpp:54`；Load/Save：`WeaselServer/PhrasesDialogIPC.cpp:383-486` |
| F6 | 文本上屏注入器已存在：剪贴板 + 粘贴快捷键方案（spec 097 诉求 2），入口 `fluxing::InjectTextWithFallback(text)` | `WeaselServer/PhrasesDialogIPC.cpp:348-355`；`include\FluxingTextInjector.h` |
| F7 | 前台窗口捕获已存在（v0.19.0.52，InjectText 抢 foreground 问题的处理） | `WeaselServer/PhrasesDialogIPC.cpp:11` include `ForegroundCapture.h`；`WeaselServer\ForegroundCapture.h` |
| F8 | mac 风 UI 控件库 FluxingComponents v0：Button/Toggle/Panel/Label/D2DRenderer/Theme；暗色主题跟随系统已 ship；多 DPI（100/150/200）已验证 | `WeaselUI/FluxingComponents/`；清单 §2 D1–D4 |
| F9 | 对话框与服务端经命名管道通信（`include\FluxingPipeProtocol.h`），服务端负责 YAML 加载与子进程生命周期 | `WeaselServer/PhrasesDialogIPC.cpp:1-80`；`include\FluxingPipeProtocol.h` |
| F10 | `custom_phrase.txt`（编译进 `custom_phrase.table.bin`）是 **Rime 引擎的编码短语机制，与对话框的 phrases.yaml 是两套东西**；FluxPhrase 的互通对象是 phrases.yaml | 清单 §2 G1；`test/TestFluxingCloud/TestFluxingCloud.cpp:135` |
| F11 | **phrases.yaml 的读写是手写逐行解析器（`LoadPhrasesFromYaml`/`SavePhrasesToYaml`），不经过 yaml-cpp**；yaml-cpp 仅用于 FluxingConfigEditor（有保留 key 顺序的封装 YamlRoundTrip，不保留注释，默认缩进 2 空格）；yaml-cpp vendored 于 librime submodule 的 deps（29 个 src/*.cpp） | `WeaselServer/PhrasesDialogIPC.cpp:383-486`；`FluxingConfigEditor/YamlRoundTrip.h/.cpp`；`librime\deps\yaml-cpp\include\yaml-cpp\yaml.h`、`librime\deps\yaml-cpp\src\` |
| F12 | 成熟测试基建：16 个测试工程一键套件、判别力负对照方法论、事故库 L01–L158 | 清单 §2 B4、K3、K4；`scripts/test-infra/run-test-suite.bat` |
| F13 | NSIS 安装器经验：UTF-8 BOM + 100% CRLF 脚本规范、静默安装参数契约 | 清单 §2 A5/A6；`install_nsis.bat` |
| F14 | 快捷面板有「失焦自动隐藏 + 宽限期」与常驻模式的处理经验（含真机缺陷修复记录） | 清单 §2 E4、C10；`WeaselServer/QuickPanelDialog.cpp` |
| F15 | **AttachThreadInput 方案已于 v0.19.0.55 被 Fluxing 实测删除**（Win11 22H2+ foreground 限制极严仍拒）；现行 MT_INJECT 流程 = Hide 先于注入 + 缓存前台 HWND（`fluxing::foreground_restore::GetHwnd()`）+ 注入后 best-effort `SetForegroundWindow` 恢复 | `WeaselServer/PhrasesDialogIPC.cpp:247-274` |
| F16 | 注入延时实测口径：旧逐字 SendInput 每字穿前台应用 IME/TSF 栈 ≈3.1ms/字（103 字 ~600ms 可见延时）；剪贴板+粘贴一次性提交只剩 4 个按键事件；剪贴板被独占 ⇒ 降级回逐字注入 | `WeaselServer/PhrasesDialogIPC.cpp:350-353`（注释）；`include\FluxingTextInjector.h` |

**推断（未验证，M0/M3 需实证）**：
- Fluxing 的 Alt+. 注册机制（RegisterHotKey 全局 / 低阶钩子 / 仅输入法会话内）未核实 → 决定共存策略，M3 验证。
- `LoadPhrasesFromYaml` 对超集文件的容忍度：**静态推断（行级证据）= 大概率不容忍**——未知非空行直接覆盖当前条目 text（`PhrasesDialogIPC.cpp:443-446` 兜底分支），且 `inPhrase` 标志永不复位 ⇒ ① 条目内加未知字段（如 `id:`）污染该条目 text；② 条目列表**之后**的顶层扩展节（如 `fluxphrase:`）逐行覆盖**最后一个条目**的 text（最后一行胜出）；③ 扩展节内 `- ` 开头的行派生幻影条目。注释型扩展（`#` 前缀行）被加载器跳过（容忍），但保存器从不写注释 ⇒ 重新保存必丢。M0 夹具闸门仍须实证确认（§4.2）。
- `FluxingTextInjector` 是否已实现剪贴板还原未核实 → M4 盘点后决定复用或补齐。

---

## 3. 技术栈决策

| 项 | 决策 | 理由 |
|---|---|---|
| 语言 | **C++（MSVC，与 Fluxing 工具链一致）** | 用户标准：资源占用最小；原生编译无运行时/GC；直接复用 F2/F6/F7/F8 资产 |
| 构建 | **MSBuild 主构建**（沿用 Fluxing 发布构建统一 MSBuild 的经验），vcxproj 工程 | F1；避免 xmake 链的 VCOMP140.DLL 依赖坑（清单 B2） |
| UI | **Win32 + Direct2D（FluxingComponents）**，不引入 WPF/Qt/WebView 等重型框架 | 原计划约束 + 资源标准；控件库现成（F8） |
| YAML | **yaml-cpp**（仅用于 FluxPhrase 自家 library.yaml，从 `librime\deps\yaml-cpp` vendored 复制进本仓库）+ **逐字提取 Fluxing 手写 codec**（用于 phrases.yaml 兼容读写） | phrases.yaml 不经过 yaml-cpp（F11），兼容必须靠手写解析器同源；yaml-cpp 只承担自家富模型序列化 |
| 悬浮窗 | `WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW` + `SW_SHOWNOACTIVATE`；按键捕获首选**面板可见期间安装低阶键盘钩子、隐藏即卸载**，备选**「允许激活 + 隐藏时恢复前台」**（Fluxing 实证模式，F15）；M3 首日 spike 定案 | 不抢焦点是 P0 硬约束；F14 有失焦处理经验可参考；AttachThreadInput 备选已废弃（F15：v0.19.0.55 实测删除） |
| 全局热键 | `RegisterHotKey`，失败码 `ERROR_HOTKEY_ALREADY_REGISTERED` 即冲突提示 | 标准方案；与 Fluxing 共存见 §9-R2 |
| 上屏 | 模式1 复用/扩展 `FluxingTextInjector`（剪贴板+粘贴+还原）；模式2 `SendInput` + `KEYEVENTF_UNICODE`（处理代理对） | F6/F16；原计划双模式 |
| 托盘/单实例 | `Shell_NotifyIcon` + 命名互斥体 | 标准方案 |
| 测试 | 纯函数单测工程（仿 Fluxing `test/Test*` 模式）+ **判别力负对照**（坏样本必须能判红）+ 真机验收清单 | F12；资源与性能预算进 §8 硬验收 |
| 安装包 | **NSIS**（沿用 F13 脚本规范）+ 绿色单文件 exe 双形态 | 用户裁决：公开发布 |

落选方案备查：C#（需 .NET 运行时，内存大一个量级）；Rust（资源并列最小但零复用、工期最长）；Tauri/Electron（WebView2 依赖，内存最大，不抢焦点最难做对）。rust-anything 迁移工具已评估（2026-12-03）：它是「老程序迁 Rust 并验证行为不变」的工具，需要原程序当标准答案、整应用模式仅 CLI/HTTP、支持表无 C++、沙箱无 Windows，对本项目（全新 Windows GUI 程序）无帮助，不安装；语言选型维持 C++（用户确认）。

---

## 4. 数据格式与映射规则

### 4.1 两端数据模型

| | Fluxing（phrases.yaml） | FluxPhrase（富模型） |
|---|---|---|
| 字段 | text + category（F5；权威 schema 见 `docs/phrases-yaml-format-guide.md`，M0 输出） | id, content, code, category_id, sort, create_time, update_time |
| 分类 | 有：平铺单级分类名（空=无分类）；无排序/时间戳/层级 | 有（category_id, name, sort, parent_id 预留二级） |
| 位置 | `%AppData%\Fluxing\phrases.yaml` | `%AppData%\FluxPhrase\library.yaml` |

### 4.2 FluxPhrase 存储格式（默认方案 + M0 验证闸门）

**默认**：`library.yaml` 采用 Fluxing phrases.yaml 条目 schema 的**超集**——短语条目字段与 Fluxing 完全一致，另加 `fluxphrase:` 扩展节存放分类表、排序、时间戳、id。

**静态推断（2026-12-03 源码精读，证据见 §2 推断条 2）**：Fluxing 加载器**大概率不容忍**超集——未知行覆盖条目 text、条目列表后的顶层扩展节污染最后一个条目、扩展节内 `- ` 行派生幻影条目。**转换器降级方案是预期定案**。注释型扩展（`# fluxphrase: ...`）可被加载器容忍，但保存器必丢注释，只能作辅助说明、不能承载结构化数据。

**M0 验证闸门**：用自造夹具（不动真实用户数据）测试 Fluxing `LoadPhrasesFromYaml`（逐字提取的同源 codec）对超集文件的容忍度：
- 容忍（忽略扩展节）→ 超集方案成立，导入导出可直接文件级互认；
- 不容忍 → **降级方案**：FluxPhrase 自用格式不变，导入导出走转换器（导出时剥离扩展节生成纯 Fluxing 文件；导入时解析纯 Fluxing 文件并补默认元数据）。
- 无论哪种结果，**Fluxing 侧重新保存文件可能丢弃扩展节**（有损往返）必须在文档与 UI 明示。

### 4.3 导入导出映射规则（默认，供审阅）

**导入（Fluxing → FluxPhrase）**：
- `text → content`；**无 code 来源**（Fluxing 无编码字段；code 是 FluxPhrase 自有可选字段，导入时置空）。
- 分类：按 `category` 名匹配已有分类，无匹配则自动新建（顶级）；空分类落入默认分类（category_id=0，虚拟分类，不占分类表行）；原文件顺序 → sort。
- 时间戳 = 导入时刻；id 新生成。
- 重复内容策略：默认跳过已存在相同 content+分类名 的条目，导入报告列出跳过数。

**导出（FluxPhrase → Fluxing）**：
- `content → text`；分类名 → `category`（多级分类压平取叶子名；默认分类写空）。
- **code、排序、时间戳不携带**（Fluxing 无此概念）；导出前 UI 明示「层级、编码、排序信息不会保留」。
- 导出为独立文件供用户手动放入 Fluxing 用户目录，**不自动覆盖 Fluxing 正在使用的文件**；提供「导出前自动备份目标文件」选项。

### 4.4 容错

- YAML 损坏：容错解析（能救多少救多少）+ 错误日志 + 自动备份损坏文件（`.corrupt-时间戳` 后缀），不静默丢数据。
- 空文件/空分类/超长条目/字符编码异常（UTF-8 BOM、CRLF）：边界单测全覆盖，负对照判别。
- 历史版本差异：M0 格式说明文档记录已知变体；导入器对缺失字段给默认值。

---

## 5. 架构与模块拆分

| 模块 | 来源（修订） | 职责 | 复用证据 |
|---|---|---|---|
| `phrase-core` | **提取自 Fluxing**（PhrasesDialogIPC 的 YAML 加载/保存 + PipePhrase 模型），扩展富模型 | 纯无 UI 静态库：模型、序列化、CRUD、分类、搜索过滤、排序、导入导出转换；**禁止依赖 IPC/输入法引擎/rime_api** | F4/F5/F9/F11 |
| `text-sender` | **提取自 Fluxing**（FluxingTextInjector + ForegroundCapture），补齐还原与 SendInput 模式 | 前台窗口探测、剪贴板托管与回滚、SendInput 注入、失败日志 | F6/F7/F16 |
| `ui-components` | **复制 FluxingComponents** | Panel/Label/Button/Toggle/D2DRenderer/Theme；暗色主题、DPI | F8 |
| `manager-window` | **以 FluxingPhrasesDialog 为基座改造** | 短语&分类管理主窗口：CRUD、分类树、拖拽排序、导入导出 UI | F2 |
| `ui-float-panel` | **新建**（用 ui-components 搭） | 不抢焦点悬浮双栏面板、搜索框、键盘导航、选中态、固定位置+拖动记忆 | F8/F14 参考 |
| `global-hotkey` | 新建 | RegisterHotKey、冲突检测、自定义热键、与 Fluxing 共存策略 | §9-R2 |
| `tray-service` | 新建 | 托盘图标/菜单、单实例互斥体 | — |
| `config` | 新建 | `%AppData%\FluxPhrase\config.yaml`：热键、上屏模式、面板位置、日志级别 | — |
| `main` | 新建 | 入口组装、消息循环、生命周期 | — |

架构原则修订：phrase-core 仍是独立纯库（未来可回供 Fluxing 引用），但**本项目不要求 Fluxing 侧做任何改造**；两端互通靠格式兼容 + 手动导入导出（用户裁决 #2）。

目录布局（建议）：
```
flux-phrase/
  src/phrase-core/      # 纯库 + 单测
  src/text-sender/
  src/ui-components/    # 复制自 FluxingComponents
  src/manager-window/
  src/ui-float-panel/
  src/app/              # hotkey/tray/config/main
  thirdparty/yaml-cpp/
  test/                 # 仿 Fluxing Test* 工程
  installer/            # NSIS
  docs/                 # 格式说明、迁移指南、测试报告
```

---

## 6. 需求分级（修订）

### P0｜MVP（必须全部完成）

**数据层**：富模型 + 分类模型（parent_id 预留，二级 UI 不启用）；library.yaml 持久化（§4.2）；CRUD；拖拽排序；**双向导入导出 Fluxing phrases.yaml（从 P1 提升为 P0——它是用户选定的共享机制）**；损坏容错。

**全局热键**：默认 Alt+.；按一次唤起/再按隐藏；冲突检测+提示+自定义；**与 Fluxing 共存行为定义并真机验证**（§9-R2）。

**悬浮面板**：无边框、置顶、不抢焦点；左分类右短语+顶部搜索；实时过滤（**大小写不敏感子串匹配 content+分类名**；M0 盘点记录 Fluxing 对话框实际搜索能力作参照）；**固定位置弹出、可拖动、位置记忆**。

**面板交互**：鼠标点击上屏并关闭；↑↓ 导航、Enter 上屏、ESC 关闭；鼠标切换分类。

**text-sender**：剪贴板模式（粘贴后还原文本类剪贴板内容；**非文本格式（图片/文件）不还原，检测到时降级提示或建议切 SendInput 模式**——MVP 明示边界）；SendInput Unicode 模式；前台窗口探测；异常捕获写日志。

**托盘&单实例**：托盘常驻；菜单=管理编辑器/设置/退出；命名互斥体单实例（二次启动唤起已有实例的管理窗口）。

**基础配置**：热键、上屏方式、面板位置记忆、日志级别。

**异常容错**：损坏文件容错+备份；空短语/空分类边界；日志区分调试/错误，正式版默认错误级。

### P1｜稳定后迭代

批量导入 csv/txt、批量删除/移动分类；二级分类 UI；备注/编码别名字段 UI（code 为 FluxPhrase 自有字段，P0 模型已预留，导入无 code 来源）；连续粘贴模式（上屏不关面板）；浅色/深色主题切换（暗色跟随系统大概率随 ui-components 免费获得，P0 验证后若已可用则提前）；开机自启开关；短语库一键备份。

### P2｜远期（不纳入首期）

模板变量 {date}/{clipboard}；多套短语库切换；Espanso/Beeftext 单向导入；局域网同步；ARM64 构建；拼音搜索增强。

---

## 7. 里程碑路线图（修订工期）

> 原计划 6.5~8.5 天建立在「phrase-core 现成可提」的假设上；实证后提取、共存验证、公开发布打包增加工作量，修订为 **11~17 天**。复用资产抵消了大部分新增 UI 工作量。

### M0：格式盘点 + phrase-core 提取（2~3 天）
1. 通读 `PhrasesDialogIPC.cpp` 的 Load/Save 与 `include\FluxingPipeProtocol.h`，输出 `docs/phrases-yaml-format-guide.md`（字段、编码、容错、已知变体）。
2. 盘点 FluxingTextInjector / ForegroundCapture / FluxingComponents 的可提取边界与依赖。
3. 提取 phrase-core 纯库（模型+YAML+搜索+排序），扩展富模型与导入导出转换器；yaml-cpp vendored。
4. **超集容忍度验证闸门**（§4.2，自造夹具，不碰真实数据）→ 定存储方案。
5. 单测：CRUD、序列化往返、导入真实格式样本、损坏文件负对照（坏样本必须判红）。
6. 新建 flux-phrase 骨架 + MSBuild 工程。

**验收**：phrase-core 独立编译通过；格式说明文档落盘；用 Fluxing 真实 phrases.yaml 的**副本**导入导出往返无误；负对照判别力证明；存储方案定案。

### M1：托盘 + 单实例 + 配置（1~2 天）
托盘图标/菜单、互斥体单实例、config.yaml 读写、日志框架（滚动、级别）。
**验收**：常驻托盘；二次启动不多开；改配置重启生效；日志按级别输出。

### M2：管理窗口（2~3 天）
以 FluxingPhrasesDialog 为基座：分类树（左）+ 短语列表（右）、CRUD 对话框、拖拽排序、导入导出 UI（含损失提示与备份选项）。
**验收**：增删改分类/短语重启不丢；拖拽排序持久化；导入导出走通真实样本；空库首启有引导文案。

### M3：全局热键 + 悬浮面板（2~3 天，焦点 spike 优先）
1. **首日 spike**：不抢焦点窗口 + 低阶钩子按键捕获方案验证（唤起前后前台窗口 HWND 不变、原输入框光标不丢）；失败则换备选方案再验。
2. RegisterHotKey + 冲突检测 + 自定义热键 UI。
3. **Fluxing 共存验证**：查明 Fluxing Alt+. 注册机制；定义并实测共存行为（Fluxing 运行/未运行 × 输入法激活/未激活 四象限）。
4. 面板双栏 + 搜索 + 键盘导航 + 固定位置/拖动记忆。

**验收**：任意窗口 Alt+. 弹出/隐藏；焦点不丢（HWND 判据）；↑↓/Enter/ESC/鼠标全通；搜索过滤正确；与 Fluxing 共存四象限行为符合定义且无崩溃；多 DPI/多显示器位置正确。

### M4：文本上屏（2 天，重点测试）
复用/扩展 FluxingTextInjector；剪贴板还原（文本类）；SendInput Unicode 模式（代理对、速率）；前台探测；失败日志。
**验收**：兼容矩阵（§10）逐项实测；剪贴板原文本内容还原判据通过；非文本剪贴板降级提示正确；提权窗口/远程桌面按预期降级并日志。

### M5：设置 + 容错 + 稳定性打磨（1~2 天）
设置界面（热键/上屏模式/日志级别）；异常路径全览；长稳测试（常驻 24h 内存无增长）；**资源预算实测**（§8）。
**验收**：P0 全闭环；资源预算达标；边界场景友好；无崩溃。

### M6：打包 + 回归 + 发布准备（1~2 天）
NSIS 安装包（F13 规范）+ 绿色 exe；安装/卸载/升级干净（注册表、残留文件检查）；README + 迁移指南 + 快捷键说明；全流程回归；SmartScreen 无签名的预期与说明文档。
**验收**：干净虚拟机装/卸无残留；回归全绿；文档齐套；发布产物清单落盘。

### M7：P1 迭代（MVP 稳定后按需）
逐项开发、单独验收。

---

## 8. 资源与性能预算（硬验收，M5 实测）

用户选型标准 = 资源占用最小，故列为验收闸门而非愿望：

| 指标 | 目标 | 测量方式 |
|---|---|---|
| 空闲常驻工作集 | ≤ 20 MB | 托盘常驻 10 分钟后任务管理器/性能计数器 |
| 面板唤起峰值工作集 | ≤ 50 MB | 唤起+搜索操作期间峰值 |
| 分发包体积 | 绿色 exe ≤ 10 MB；安装包 ≤ 15 MB | 产物实测 |
| 运行依赖 | 零第三方运行时（VC++ 运行库静态链接或随包） | 干净虚拟机验证 |
| 热键→面板可见 | ≤ 200 ms | 计时日志 |
| 搜索过滤响应 | ≤ 50 ms @ 5,000 条短语 | 基准夹具 |
| 长稳 | 常驻 24h 工作集增长 ≤ 5 MB | 长稳测试 |

> **口径裁决（用户 2026-12-08 13:08，阈值数值不变）**：①「热键 → 面板首次创建」不计入 ≤200 ms 闸门；闸门口径 = 稳态（面板已创建过）热键 → 可见，探针计时取第 2 次及以后触发。②「24h 增长 ≤5 MB」按外推如实记 FAIL（当前 build +4.2 MB/轮 × 144 轮 ≈ +609 MB），暂不补跑完整 24 h；固定分配根因修复后再补完整 24 h 复验。裁决记录与证据：`docs/reports/M5-report.md` §6.8.2 / §6.11、`docs/handoff-t32-perf-option1-baton-bc-2026-12-08.md` §19。
>
> **口径裁决（用户 2026-12-22 10:4x）**：③「面板唤起峰值工作集 ≤50 MB」改按**自有口径**判（不含第三方输入法注入本进程的模块/堆：实测搜狗输入法在窗口激活瞬间注入 +27 MB 私有 / +35 MB WS，自有峰值 ≈18.7–23 MB PASS，详见 `docs/reports/M5-report.md` §6.14）。同时新增要求：**后台静默（面板未打开 / 关闭后）工作集 ≤10 MB**，已通过隐藏后/纯托盘启动时收缩工作集实现（实测 0.36–4.36 MB）。

设计规模假设：5,000 条短语、50 个分类（线性模糊搜索在此规模足够；超出再议索引，P2）。

---

## 9. 风险清单与对策

| # | 风险 | 对策 | 验证点 |
|---|---|---|---|
| R1 | 悬浮窗抢焦点/按键捕获失败（高频体验缺陷） | M3 首日 spike，NOACTIVATE+低阶钩子，备选「允许激活+隐藏时恢复前台」（F15 Fluxing 实证模式；AttachThreadInput 已废弃）；参考 F14 经验 | 唤起前后前台 HWND 不变；原输入框继续可打字 |
| R2 | **Alt+. 与 Fluxing 冲突或双触发** | M3 查明 Fluxing 注册机制；默认仍 Alt+.，注册失败即冲突提示+引导改键；共存四象限行为写入文档 | Fluxing 运行/未运行 × 激活/未激活实测 |
| R3 | 提权窗口（UIPI）注入失败 | 非提权进程无法向提权窗口 SendInput/粘贴 → 检测+降级提示；文档说明可选「以管理员运行」 | 管理员记事本实测降级路径 |
| R4 | 游戏/安全软件/远程桌面拦截注入 | 降级提示+日志；兼容矩阵标注「尽力而为」项 | 矩阵实测记录 |
| R5 | 剪贴板还原不完整（非文本格式） | MVP 只还原文本类；检测到图片/文件剪贴板时提示切换 SendInput 模式；文档明示 | 负对照：复制图片后上屏，提示正确 |
| R6 | Fluxing phrases.yaml 版本漂移/扩展节被丢弃 | M0 格式说明+容忍度闸门；导入器缺字段给默认值；有损往返 UI 明示 | 超集夹具往返测试 |
| R7 | 无代码签名 → SmartScreen 警告 | 发布文档说明；后续可购证书（开放项 §13） | 干净机安装流程记录 |
| R8 | 多 DPI/多显示器面板错位 | 复用 F8 已验证 DPI 处理；Per-Monitor v2 感知 | 100/150/200% + 双屏实测 |
| R9 | 提取代码隐含 IPC/输入法依赖导致编译不过 | M0 先画依赖边界再动手；phrase-core 单测工程独立编译即闸门 | 独立编译通过 |

---

## 10. 验收标准总原则

1. P0 全功能稳定复现；每个里程碑输出测试报告（已完成/待验证/阻塞）。
2. **判据必须有鉴别力**：好/坏样本各跑一次，坏样本必须判红；0 命中不等于生效。
3. phrase-core 独立编译，无 UI/IPC/rime 依赖；未来 Fluxing 可直接引用（本项目不改 Fluxing）。
4. 导入导出与 Fluxing 真实 phrases.yaml 副本往返无误；损失方向明示。
5. 上屏后剪贴板原文本内容不丢失（还原判据）；非文本降级提示正确。
6. 面板唤起不打断原有输入（前台 HWND + 实际打字双判据）。
7. **兼容矩阵**：记事本（Win32 与 Win11 新版）、Edge/Chrome 输入框、微信/QQ/TIM、Word/Excel、cmd/PowerShell/Windows Terminal、VS Code 逐项实测；管理员窗口、远程桌面、游戏为降级验证项。
8. 资源预算（§8）全部达标。
9. 安装/卸载/升级干净；单实例；长稳无泄漏。
10. 破坏性验收一律用自造夹具，不碰用户真实数据与 rime_claude 仓库。

---

## 11. 交付物清单

1. `flux-phrase` 源码仓库（本工作目录初始化）。
2. `phrase-core` 独立 C++ 静态库（可回供 Fluxing）。
3. `FluxPhrase-Setup-x64.exe`（NSIS）+ `FluxPhrase-portable-x64.exe`（绿色）。
4. `docs/phrases-yaml-format-guide.md`（M0）。
5. README.md：定位、与 Fluxing 关系、迁移指南（导入导出步骤+损失说明）、快捷键、兼容矩阵、构建步骤、SmartScreen 说明。
6. 每里程碑测试报告 `docs/reports/M*-report.md`。
7. 资源预算实测记录（M5）。

---

## 12. Agent 执行守则

1. **rime_claude 仓库只读**：只提取/复制代码出来，禁止在该仓库内修改、提交、运行其维护链。
2. 优先复用 Fluxing 资产（§5 来源列）；禁止封装 Espanso/Lintalist/Quick-Paste 等第三方内核作底层；可借鉴其交互细节。
3. 新增需求先判 P0/P1/P2，不随意扩范围；P2 一律不进首期。
4. 每里程碑输出测试报告：已完成项、待验证项、阻塞问题；判据带鉴别力证明。
5. 事实以盘上证据为准：引用 Fluxing 行为时给文件路径；未验证的写「推断」，不冒充已核实。
6. 资源预算（§8）是闸门，超标即阻塞，不静默放宽。
7. 破坏性测试用自造夹具；不碰用户真实短语数据。
8. 牢记定位：FluxPhrase 是系统级独立短语宿主，与 Fluxing 格式互通，不是输入法、不是文本扩展器。
9. **仓库内所有文件与目录名一律用纯英文（ASCII）**，不得含中文或其它非 ASCII 字符——GitHub 仓库首页的 README 文件列表会直接显示这些名字，中文名会让英文读者读不懂。文档**正文**可以用中文，但**文件名必须纯英文**。新增或改名文件前先查 §12.1。

### 12.1 文件与文档命名规范（用户裁决，2026-12-07）

GitHub 仓库首页在 README 下方会列出仓库文件树，文件名直接可见。本项目据此定案：

1. **文件名与目录名纯英文**：只用 ASCII 字母、数字、`-`、`_`、`.`。禁止中文、空格、全角符号。
2. **文档正文语言不限**：正文可中可英；`README.md` 为英文版，`README.zh-CN.md` 为简体中文版，两者结构对齐。
3. **改名即改引用**：文件改名后，必须同步修正仓库内所有文档对该文件名的引用（含历史台账与计划书），并确认无残留旧名。
4. **自检命令**：`git -c core.quotepath=false ls-files | Where-Object { $_ -match '[^\x00-\x7F]' }` 输出为空即达标；不加上 `core.quotepath=false` 时 git 会把中文名转义成八进制，掩盖问题。
5. **例外**：`.superpowers/`（过程产物，gitignored）与 `thirdparty/`（上游 vendored 代码）不在本规范管辖范围。
6. **提交信息纯英文（ASCII）**：GitHub 仓库首页的文件列表会在每个文件名旁显示「最近一次改动该文件的提交说明」（commit subject）。提交信息含中文，英文读者就会在文件列表里看到中文——即使文件名本身全是 ASCII。故所有 commit message（subject 与 body）一律用英文。自检：`git log --format='%s' | Where-Object { $_ -match '[^\x00-\x7F]' }` 输出为空即达标。历史遗留的中文提交说明须改写为英文并强制推送才能从文件列表消除（改写会变更提交编号，宜在首个 Release 打标签前完成）。
7. **README 截图语言须与 README 一致**：英文 `README.md` 只嵌英文界面截图（`en-*.png`，截图时强制 `en-US` + 英文短语数据）；简体中文 `README.zh-CN.md` 只嵌中文界面截图（`zh-*.png`，强制 `zh-CN` + 中文短语数据）。截图内容语言混排会让对应语言的读者看到外语文字。截图数据须用 app 原生 `library.yaml` 格式（`version: 1` 的 map），不是 Fluxing 平铺互换格式，否则主库解析为空、截到空库界面。

---

## 13. 待用户审阅的开放项（不阻塞 M0 启动）

| # | 开放项 | 默认口径 | 何时定案 |
|---|---|---|---|
| O1 | 存储超集方案 vs 转换器降级 | 静态推断倾向转换器降级（§2 推断条 2、§4.2），M0 容忍度闸门实证定案 | M0 |
| O2 | 导入分类按名映射（匹配/新建），空分类落默认分类 | 按 §4.3；如希望全部归入「Fluxing 导入」单分类可改 | 审阅时/M2 前 |
| O3 | 默认热键保持 Alt+.（与 Fluxing 冲突时提示改键） | 按 §9-R2；如希望默认避让可改 Alt+P 等 | M3 共存验证后 |
| O4 | 代码签名证书 | 首期无签名+文档说明；购买与否由用户定 | M6 前 |
| O5 | 发布渠道（GitHub Release / 自有站点） | 产物先落本地 release/，发布动作须用户当轮明确授权 | M6 |
| O6 | 剪贴板非文本格式不还原的边界 | MVP 明示降级；完整还原列 P2 评估 | 审阅时 |

---

## 附：原计划竞品调研结论（保留）

Espanso/Beeftext 为缩写扩展型，缺「开库浏览挑选」范式；CopyQ/Ditto 为剪贴板历史型，静态短语与临时内容混杂；Quick-Paste 有双栏悬浮面板但单体耦合、无法与 Fluxing 互通。FluxPhrase 的组合（系统级热键唤起 + 不抢焦点双栏面板 + 分类管理 + Fluxing 格式互通 + 原生轻量）仍无现成开源替代。
