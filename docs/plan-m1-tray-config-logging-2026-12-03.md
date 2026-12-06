# FluxPhrase M1 实施计划：托盘 + 单实例 + 配置 + 日志

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 交付 M1——常驻托盘应用（`Shell_NotifyIcon`）+ 命名互斥体单实例 + `config.yaml` 读写 + 分级滚动日志框架，并顺带闭合 M0 遗留修复波（M1 落盘检测缺陷 / M3 往返断言缺口 / M5 注释过宽）。

**Architecture:** 新增 4 个 Win32 原生静态库 + 1 个 exe，全部以 MSBuild vcxproj 接入 `flux-phrase.sln`：`flux-config`（纯逻辑，yaml-cpp 读写，无 UI 依赖）、`flux-logging`（纯逻辑，分级过滤 + 文件滚动）、`flux-tray`（命名互斥体 + `Shell_NotifyIcon` + 菜单）、`fluxphrase-app`（exe：消息循环 / 托盘宿主 / 生命周期）。yaml-cpp 从 phrase-core 内联编译改为**独立静态库 `yaml-cpp.lib`**（vendored 文件一字不动），使第二个库也能用 YAML 而不产生反向依赖。`phrase-core` 仍是纯库、不含任何 UI/IPC/rime 依赖。

**Tech Stack:** C++17 / MSVC v143 x64 / MSBuild（`flux-phrase.sln` 扩至 7 个 vcxproj）/ yaml-cpp（vendored 自 rime_claude，29 个 `src/*.cpp` 改编进独立 `yaml-cpp.lib`，92 个 vendored 文件字节不动）/ Win32（`Shell_NotifyIcon`、`CreateMutexW`、`SHGetFolderPathW`、`CreateDIBSection`/`CreateIconIndirect`、`GetLocalTime`、`MoveFileExW`）/ 自制最小测试 harness（零网络依赖，`TEST_CASE`/`CHECK`/`CHECK_EQ`）/ PowerShell 7 驱动脚本 / git。

**Spec:** `F:\soft\00selfmade\fluxphrase\docs\fluxphrase-development-plan-v2.md`（已批准订正版）§7 M1（:230-232）+ §3 技术栈（:92-107）+ §5 模块拆分（:153-182）+ §4.4 容错（:145-149）+ §8 资源预算（:263-277）。本计划覆盖 v2 §7 M1 全部 4 项 + 验收；M2–M7 另出计划。

**M0 基线（盘上回读，2026-12-03 20:1x）**：HEAD=`b9297ed`（M0 收口交接），`main` 与 `m0-phrase-core` 同指该提交；`39 tests, 0 failed` / `EXITCODE=0`；`search_all_ms=1.431 hits=5000`、`search_selective_ms=1.341 hits=1`；`TOLERANCE_VERDICT: SUPERSET_NOT_TOLERATED`；真实样本 `[SKIP]`（`%APPDATA%\Fluxing\phrases.yaml` 不存在）。M1 开工不得回归这 39 项。

---

## Global Constraints

以下精确值逐字来自 spec §8（资源与性能预算·硬验收）：

- 空闲常驻工作集 ≤ 20 MB（托盘常驻 10 分钟后任务管理器/性能计数器）
- 面板唤起峰值工作集 ≤ 50 MB（唤起+搜索操作期间峰值）
- 分发包体积：绿色 exe ≤ 10 MB；安装包 ≤ 15 MB（产物实测）
- 运行依赖：零第三方运行时（VC++ 运行库静态链接或随包；干净虚拟机验证）
- 热键→面板可见 ≤ 200 ms（计时日志）
- 搜索过滤响应 ≤ 50 ms @ 5,000 条短语（基准夹具）
- 长稳：常驻 24h 工作集增长 ≤ 5 MB（长稳测试）
- 设计规模假设：5,000 条短语、50 个分类（线性模糊搜索在该规模足够；超出再议索引，P2）
- **M1 阶段实际生效的闸门**：**空闲常驻工作集 ≤ 20 MB**（托盘常驻 10 分钟实测）+ **零第三方运行时**（`/MT` 静态链接）；搜索 ≤50 ms@5000 由 M0 已验证、须保持不回归。其余指标 M5 实测。超标即阻塞，不静默放宽。

以下守则逐字来自 spec §12（Agent 执行守则）：

1. **rime_claude 仓库只读**：只提取/复制代码出来，禁止在该仓库内修改、提交、运行其维护链。
2. 优先复用 Fluxing 资产（§5 来源列）；禁止封装 Espanso/Lintalist/Quick-Paste 等第三方内核作底层；可借鉴其交互细节。
3. 新增需求先判 P0/P1/P2，不随意扩范围；P2 一律不进首期。
4. 每里程碑输出测试报告：已完成项、待验证项、阻塞问题；判据带鉴别力证明。
5. 事实以盘上证据为准：引用 Fluxing 行为时给文件路径；未验证的写「推断」，不冒充已核实。
6. 资源预算（§8）是闸门，超标即阻塞，不静默放宽。
7. 破坏性测试用自造夹具；不碰用户真实短语数据。
8. 牢记定位：FluxPhrase 是系统级独立短语宿主，与 Fluxing 格式互通，不是输入法、不是文本扩展器。

M1 追加硬约束：

- **`phrase-core` 保持纯库**：禁止依赖 IPC/输入法引擎/rime_api/UI；本计划对其唯一改动是 Task 0 的落盘检测修复（不引入新依赖）。
- **vendored yaml-cpp 冻结禁改**：`thirdparty\yaml-cpp\**` 的 92 个文件**字节不动**（Task 1 只改构建接线，不改文件；改完必须重跑 92/92 字节审计）。
- **判据必须有鉴别力**：好/坏样本各跑一次，坏样本必须判红；0 命中不等于生效。Task 0 含变异证明（green → mutant-red → restore-green）。
- **真实用户数据只读**：M1 只碰 `%APPDATA%\FluxPhrase\config.yaml` 与 `%LOCALAPPDATA%\FluxPhrase\logs\`；**绝不读写真实 `%APPDATA%\Fluxing\phrases.yaml`**（M0 遗留 W1 补验仍是独立事项）。
- **不打包不发布**：M1 只产出构建产物 `build\Release\FluxPhrase.exe`；NSIS/绿色包/GitHub Release 属 M6，M1 一律不做，不打 tag、不 push（无远端）。
- **无远端**：remote-count=0 ⇒ 全程不 push、不 force-push。

---

## 计划修订授权（相对 M0 计划的显式修订）

M0 计划对若干文本/结构做了**逐字锁定**（见 `docs\plan-m0-phrase-core-2026-12-03.md` 与 `docs\reports\M0-final-review.md` §Minor）。M1 开工即视为用户对下列修订的授权；若用户不批准本计划，则以下修订**一律不执行**，M0 锁定文本保持原样：

| # | M0 锁定项 | M1 修订 | 理由 | 风险 |
|---|---|---|---|---|
| R1 | `Model.cpp:167-172` `SaveLibrary` 的 `return f.good()` 形状（brief:413-418 / plan:1491 锁定） | 改为显式 `flush()` + `close()` 后再取 `good()`（镜像 `FluxingCodec.cpp:133-134` 的 close→good），并抽出可测缝 `WriteLibraryYaml(std::ostream&, const Library&)` | M0 终审 Minor M1：磁盘满/IO 错误时 flush 失败被漏检 ⇒ 可能未落盘却报成功（静默数据丢失）。M1 要写 `config.yaml`，同一模式会被复制，必须先止血 | 只改落盘时序，不改文件格式与对外签名语义（`SaveLibrary(path, lib)` 签名不变） |
| R2 | `test/test_model.cpp:71-77` roundtrip 断言清单（brief:102-108 锁定） | 增加 2 条 `CHECK_EQ`：`code` 与 `update_time` | M0 终审 Minor M3：字段实现可读写但无断言覆盖 | 纯测试加强，零生产行为变更 |
| R3 | `test/test_tolerance_gate.cpp:81` G7 注释原文 | 注释收窄到夹具 `:82-87` 实际断言的内容（空白保留），并指向 `test_fluxing_codec.cpp:95-105` 的内嵌引号覆盖 | M0 终审 Minor M5：注释声称的覆盖面大于夹具实际断言 | 纯注释，零行为变更 |
| R4 | M0 Task 1 的构建接线：`phrase-core.vcxproj` 内联编译 `..\..\thirdparty\yaml-cpp\src\*.cpp`（yaml-cpp 符号落在 phrase-core.lib 内） | 新建独立静态库 `thirdparty\yaml-cpp.vcxproj`（**放在 vendored 目录之外**，保持 `thirdparty\yaml-cpp\**` 恰好 92 个文件不变），`phrase-core.vcxproj` 改为 ProjectReference | `flux-config` 需要 YAML；若不拆库，config 只能反向依赖 phrase-core.lib，或重复编译 29 个文件 | vendored 文件零改动；92/92 字节审计必须重跑并仍为 92 |

**不在 M1 修订范围、维持 deferred（带裁决）**：

- **M6**（`docs\phrases-yaml-format-guide.md:63` §7 本体旧措辞）——O7b 裁决有意留本体；该句「陈旧但非假」（静态推断确为原依据，现已实证）。M1 不碰该文件，留 backlog。
- **Converter 导出 O(n²) 去重 → unordered_set**——M1 无导出路径，规模未达触发点，留 backlog。
- **harness 失败形态可读化**（M0 triage T4：CHECK 非致命 + 无 `back[0]` 守卫 ⇒ 目录缺失类失败表现为进程崩溃而非逐用例红）——M1 新增测试会加剧该症状，但**修复它属 M0 既有 brief 行为**，需单独授权；M1 只在新增测试里自备守卫（不依赖 `back[0]`）。
- **M4**（`AddPhrase/AddCategory` 返回 vector 元素引用 ⇒ 潜在悬空引用）——plan-mandated API 形状，M1 不触碰调用路径，留 backlog。

---

## 设计决定（spec 未定项，本计划自行拍板；用户可推翻）

| # | 议题 | 决定 | 理由 |
|---|---|---|---|
| D1 | 二次启动行为 | 检测到已有实例 ⇒ **不建托盘图标、不弹窗，直接退出（退出码 0）**，写一行日志 | M1 无管理窗口（管理窗口 M2 才交付），唤起语义无处可唤；先不引 IPC，M2 再升级 |
| D2 | 互斥体名 | `Local\FluxPhrase.SingleInstance.v1` | `Local\` = 不跨会话可见；带版本号便于未来改协议 |
| D3 | `config.yaml` 路径 | `%APPDATA%\FluxPhrase\config.yaml`（spec §5 已定） | 漫游配置是用户资产；缺失时自动创建（`SHGetFolderPathW` + `CSIDL_FLAG_CREATE`） |
| D4 | 日志路径 | `%LOCALAPPDATA%\FluxPhrase\logs\fluxphrase.log` | 日志**不**随漫游（漫游会把日志同步到别的机器，无意义） |
| D5 | 日志滚动 | 单文件 ≥ **5 MB** 滚动为 `.1.log`，最多保留 **3** 个历史（`.1/.2/.3`），再新则丢最旧 | v2 §8 要求零运行时 + 小包体；滚动参数写死在 `flux-logging`，M5 可配置化 |
| D6 | 日志级别 | `debug < info < warn < error`；**正式版默认 error**（spec §204「正式版默认错误级」） | 减少后台写入与磁盘占用 |
| D7 | 配置生效时机 | **改配置需重启生效**（spec M1 验收原文「改配置重启生效」）⇒ 启动时读一次 | 与 spec 口径一致，不引入热重载 |
| D8 | 托盘图标 | 运行时用 GDI 生成 16/32/48 三尺寸 HICON（无二进制资源依赖）；M6 打包时替换为正式 `.ico` | 本仓禁止引入二进制资产流程；占位图标保证 M1 真机验收「看得见」 |
| D9 | 托盘菜单 | `管理编辑器`（禁用，M2 交付）/ `设置`（禁用，M5 交付）/ `退出`（启用） | spec §200 菜单形状一次定死，M2/M5 只解除禁用 |
| D10 | `config.yaml` schema | `version: 1` + `log_level` + 预留 `hotkey` / `inject_mode` / `panel_x` / `panel_y`（M3/M4/M5 消费） | schema 一次定版，避免后续迁移 |
| D11 | 单实例无 IPC | M1 不引入命名管道/窗口消息跨进程通信 | M1 验收只需「不多开」；IPC 留给 M2 的唤起语义 |

---

## File Structure

```
flux-phrase/
  docs/
    plan-m1-tray-config-logging-2026-12-03.md   # 本文件
    reports/M1-report.md                        # Task 6 产出（里程碑报告）
    handoff-m1-2026-12-03.md                    # Task 7 产出（收口交接）
  src/
    phrase-core/                                 # 既有；Task 0 仅改 1 处落盘时序
      include/phrasecore/Model.h                # Modify: 新增 WriteLibraryYaml 声明
      src/Model.cpp                              # Modify: R1 落盘时序修复
    config/                                      # 新增：配置库（纯逻辑）
      include/fluxconfig/Config.h
      src/Config.cpp
      config.vcxproj
    logging/                                     # 新增：日志库（纯逻辑）
      include/fluxlogging/Logging.h
      src/Logging.cpp
      logging.vcxproj
    tray/                                        # 新增：托盘/单实例（Win32 集成）
      include/fluxtray/Tray.h
      src/Tray.cpp
      tray.vcxproj
    app/                                         # 新增：exe
      src/main.cpp
      src/TrayHost.cpp
      src/TrayHost.h
      fluxphrase-app.vcxproj
  test/
    harness.h                                    # 既有，不改
    main.cpp                                     # 既有，不改（TEST_CASE 自动注册）
    test_model.cpp                               # Modify: R2 追加 2 条 CHECK_EQ
    test_tolerance_gate.cpp                      # Modify: R3 注释收窄
    test_config.cpp                              # 新增
    test_logging.cpp                             # 新增
    test_tray.cpp                                # 新增
  thirdparty/
    yaml-cpp/                                    # vendored，92 文件字节不动
    yaml-cpp.vcxproj                             # 新增：独立静态库（放在 vendored 目录外）
  tools/
    build-and-test.ps1                           # Modify: 构建 app + 跑测试 + 打印 exe 路径
    m1-acceptance.ps1                            # 新增：真机验收脚本
```

工程清单（`flux-phrase.sln` 共 7 个工程，GUID 按现有命名法顺延）：

| 工程 | 类型 | GUID | 产出 |
|---|---|---|---|
| `phrase-core` | StaticLibrary（既有） | `{6A1B2C3D-0001-4A0A-9E01-000000000001}` | `build\$(Configuration)\phrase-core.lib` |
| `yaml-cpp` | StaticLibrary（新增） | `{6A1B2C3D-0003-4A0A-9E03-000000000003}` | `build\$(Configuration)\yaml-cpp.lib` |
| `flux-config` | StaticLibrary（新增） | `{6A1B2C3D-0004-4A0A-9E04-000000000004}` | `build\$(Configuration)\flux-config.lib` |
| `flux-logging` | StaticLibrary（新增） | `{6A1B2C3D-0005-4A0A-9E05-000000000005}` | `build\$(Configuration)\flux-logging.lib` |
| `flux-tray` | StaticLibrary（新增） | `{6A1B2C3D-0006-4A0A-9E06-000000000006}` | `build\$(Configuration)\flux-tray.lib` |
| `phrase-core-tests` | Application（既有，扩编） | `{6A1B2C3D-0002-4A0A-9E02-000000000002}` | `build\$(Configuration)\phrase-core-tests.exe` |
| `fluxphrase-app` | Application（新增） | `{6A1B2C3D-0007-4A0A-9E07-000000000007}` | `build\$(Configuration)\FluxPhrase.exe` |

> 既有测试工程名保持 `phrase-core-tests`（不改名，避免动构建脚本路径与既有 CI 习惯）；M1 起它同时承载 config/logging/tray 的用例，在 `docs\reports\M1-report.md` 中说明该改名延后到 M6。

---

## Task 0: M0 遗留修复波（R1+R2+R3，含判别力变异证明）

**Files:**
- Modify: `src\phrase-core\include\phrasecore\Model.h`（新增 `WriteLibraryYaml` 声明）
- Modify: `src\phrase-core\src\Model.cpp:166-172`（落盘时序）
- Modify: `test\test_model.cpp:71-77`（R2 追加断言）
- Modify: `test\test_tolerance_gate.cpp:81`（R3 注释收窄）
- Test: `test\test_model.cpp`（新增 `model_save_flush_failure_detected`）

**Interfaces:**
- Consumes: 无（既有 `Library`/`SaveLibrary`）
- Produces:
  - `bool phrasecore::WriteLibraryYaml(std::ostream& out, const Library& lib)` — 只做序列化并写流，不负责 flush/close；返回写完后 `out.good()`
  - `bool phrasecore::SaveLibrary(const std::wstring& path, const Library& lib)` — 签名不变，语义变为「写完 + flush + close 后才返回是否成功」

- [ ] **Step 1: 写失败测试（可测缝）**

在 `test\test_model.cpp` 追加（需 `#include <streambuf>` 与 `<sstream>`）：

```cpp
namespace {
// 写成功、只在 flush(sync) 阶段失败的流缓冲：模拟"磁盘满/IO 错误发生在 flush 时"
struct FlushFailBuf : std::streambuf {
  int overflow(int c) override { return c; }  // 写阶段成功
  int sync() override { return -1; }          // flush 阶段失败
};
}  // namespace

TEST_CASE(model_save_flush_failure_detected) {
  FlushFailBuf buf;
  std::ostream os(&buf);
  os << "payload";
  CHECK(os.good());                          // 前置：写阶段没坏
  CHECK(!phrasecore::CommitStream(os));     // flush 失败必须被检出
}
```

- [ ] **Step 2: 跑测试确认红**

Run: `pwsh -NoProfile -File tools\build-and-test.ps1`
Expected: 编译失败（`phrasecore::CommitStream` 未声明）⇒ 记为红。

- [ ] **Step 3: 实现可测缝 + 落盘时序修复**

`src\phrase-core\include\phrasecore\Model.h` 增加：

```cpp
#include <iosfwd>
...
// 只序列化到流（不 flush/close）；返回写完后流是否仍健康
bool WriteLibraryYaml(std::ostream& out, const Library& lib);
// flush + close 后返回最终是否成功（磁盘满等 flush 期错误在此暴露）
bool CommitStream(std::ostream& out);
```

`src\phrase-core\src\Model.cpp` 改写 `SaveLibrary` 尾部（现 `:166-172`）：

```cpp
  if (!WriteLibraryYaml(out, lib)) return false;
  std::ofstream f(path, std::ios::binary | std::ios::trunc);
  if (!f) return false;
  WriteLibraryYaml(f, lib);
  return CommitStream(f);
}
```

`WriteLibraryYaml` = 现有 `:140-165` 的序列化体（把 `out` 改为入参）；`CommitStream` 实现：

```cpp
bool CommitStream(std::ostream& out) {
  out.flush();
  out.close();
  return out.good();
}
```

> 注意 `std::ostream::close()` 会 flush；对 `std::ofstream` 调用两次 flush 无害。

- [ ] **Step 4: 跑测试确认绿**

Run: `pwsh -NoProfile -File tools\build-and-test.ps1`
Expected: `== 40 tests, 0 failed ==`（原 39 + 新 1），`EXITCODE=0`；`search_all_ms` 仍 ≤ 50。

- [ ] **Step 5: 变异证明（判别力）**

把 `CommitStream` 临时改成旧语义（不 flush/close）：

```cpp
bool CommitStream(std::ostream& out) {
  return out.good();
}
```

Run: `pwsh -NoProfile -File tools\build-and-test.ps1`
Expected: **红**——`model_save_flush_failure_detected` 失败（`CHECK(!phrasecore::CommitStream(os))` 不成立），退出码 1（变异红跑是预期形态）。
随后**逐字还原**为 Step 3 版本（用 `edit` 逆向替换，**不得用 `git checkout`**，避免行尾/BOM 破坏字节口径）。

- [ ] **Step 6: 还原后复跑确认绿**

Run: `pwsh -NoProfile -File tools\build-and-test.ps1`
Expected: `== 40 tests, 0 failed ==`、`EXITCODE=0`。日志留盘：`build\task0-green.log`、`build\task0-mutant-red.log`、`build\task0-restore-green.log`。

- [ ] **Step 7: R2 断言补强（test_model.cpp:71-77）**

在既有 roundtrip 循环的断言块内追加两条（字段名以 `Model.h` 现有声明为准，写入前先读 `Model.h` 核对 `code` / `update_time` 的确切类型）：

```cpp
    CHECK_EQ(p.code, original_code);
    CHECK_EQ(p.update_time, original_update_time);
```

`original_code` / `original_update_time` 取自写入前的源对象（循环体内已持有）。**写前必须回读 `Model.h` 确认字段名与类型**，不得凭记忆写。

- [ ] **Step 8: R3 注释收窄（test_tolerance_gate.cpp:81）**

把 G7 注释改为与夹具 `:82-87` 实际断言一致（仅空白保留），并指向内嵌引号的既有覆盖：

```cpp
// G7: 引号内首尾空白保留（夹具断言 " 你好 " 的空白不动）
// 内嵌引号的稳定往返由 test_fluxing_codec.cpp:95-105
// (codec_embedded_quotes_roundtrip) 覆盖，本夹具不断言该行为。
```

- [ ] **Step 9: 复跑 + 提交**

Run: `pwsh -NoProfile -File tools\build-and-test.ps1`
Expected: `== 40 tests, 0 failed ==`、`EXITCODE=0`。

```bash
git add src/phrase-core/include/phrasecore/Model.h src/phrase-core/src/Model.cpp test/test_model.cpp test/test_tolerance_gate.cpp
git commit -m "fix(m1): detect flush-time save failures, strengthen roundtrip assertions, narrow G7 comment"
```

---

## Task 1: 构建图重构——yaml-cpp 独立静态库（R4）

**Files:**
- Create: `thirdparty\yaml-cpp.vcxproj`
- Modify: `src\phrase-core\phrase-core.vcxproj`（去掉内联 yaml-cpp 编译，改 ProjectReference）
- Modify: `flux-phrase.sln`（新增 `yaml-cpp` 工程）
- Test: `tools\build-and-test.ps1`（无改动，仅作为闸门执行器）

**Interfaces:**
- Consumes: Task 0 的代码树
- Produces: `build\$(Configuration)\yaml-cpp.lib`；`phrase-core.vcxproj` 通过 ProjectReference 依赖它

- [ ] **Step 1: 新建 `thirdparty\yaml-cpp.vcxproj`**

复制 `src\phrase-core\phrase-core.vcxproj` 的骨架，逐项改：

```xml
<?xml version="1.0" encoding="utf-8"?>
<Project DefaultTargets="Build" xmlns="http://schemas.microsoft.com/developer/msbuild/2003">
  <ItemGroup Label="ProjectConfigurations">
    <ProjectConfiguration Include="Debug|x64">
      <Configuration>Debug</Configuration>
      <Platform>x64</Platform>
    </ProjectConfiguration>
    <ProjectConfiguration Include="Release|x64">
      <Configuration>Release</Configuration>
      <Platform>x64</Platform>
    </ProjectConfiguration>
  </ItemGroup>
  <PropertyGroup Label="Globals">
    <VCProjectVersion>17.0</VCProjectVersion>
    <ProjectGuid>{6A1B2C3D-0003-4A0A-9E03-000000000003}</ProjectGuid>
    <RootNamespace>yamlcpp</RootNamespace>
    <WindowsTargetPlatformVersion>10.0</WindowsTargetPlatformVersion>
  </PropertyGroup>
  <Import Project="$(VCTargetsPath)\Microsoft.Cpp.Default.props" />
  <PropertyGroup Condition="'$(Configuration)|$(Platform)'=='Debug|x64'" Label="Configuration">
    <ConfigurationType>StaticLibrary</ConfigurationType>
    <UseDebugLibraries>true</UseDebugLibraries>
    <PlatformToolset>v143</PlatformToolset>
    <CharacterSet>Unicode</CharacterSet>
  </PropertyGroup>
  <PropertyGroup Condition="'$(Configuration)|$(Platform)'=='Release|x64'" Label="Configuration">
    <ConfigurationType>StaticLibrary</ConfigurationType>
    <UseDebugLibraries>false</UseDebugLibraries>
    <PlatformToolset>v143</PlatformToolset>
    <WholeProgramOptimization>false</WholeProgramOptimization>
    <CharacterSet>Unicode</CharacterSet>
  </PropertyGroup>
  <Import Project="$(VCTargetsPath)\Microsoft.Cpp.props" />
  <PropertyGroup>
    <OutDir>$(SolutionDir)build\$(Configuration)\</OutDir>
    <IntDir>$(SolutionDir)build\obj\$(ProjectName)\$(Configuration)\</IntDir>
  </PropertyGroup>
  <ItemDefinitionGroup Condition="'$(Configuration)|$(Platform)'=='Debug|x64'">
    <ClCompile>
      <WarningLevel>Level4</WarningLevel>
      <SDLCheck>true</SDLCheck>
      <ConformanceMode>true</ConformanceMode>
      <LanguageStandard>stdcpp17</LanguageStandard>
      <RuntimeLibrary>MultiThreadedDebug</RuntimeLibrary>
      <MultiProcessorCompilation>true</MultiProcessorCompilation>
      <PreprocessorDefinitions>YAML_CPP_STATIC_DEFINE;WIN32_LEAN_AND_MEAN;NOMINMAX;_CRT_SECURE_NO_WARNINGS;_DEBUG;%(PreprocessorDefinitions)</PreprocessorDefinitions>
      <AdditionalIncludeDirectories>$(ProjectDir)yaml-cpp\include;%(AdditionalIncludeDirectories)</AdditionalIncludeDirectories>
    </ClCompile>
  </ItemDefinitionGroup>
  <ItemDefinitionGroup Condition="'$(Configuration)|$(Platform)'=='Release|x64'">
    <ClCompile>
      <WarningLevel>Level4</WarningLevel>
      <FunctionLevelLinking>true</FunctionLevelLinking>
      <IntrinsicFunctions>true</IntrinsicFunctions>
      <SDLCheck>true</SDLCheck>
      <ConformanceMode>true</ConformanceMode>
      <LanguageStandard>stdcpp17</LanguageStandard>
      <RuntimeLibrary>MultiThreaded</RuntimeLibrary>
      <MultiProcessorCompilation>true</MultiProcessorCompilation>
      <PreprocessorDefinitions>YAML_CPP_STATIC_DEFINE;WIN32_LEAN_AND_MEAN;NOMINMAX;_CRT_SECURE_NO_WARNINGS;NDEBUG;%(PreprocessorDefinitions)</PreprocessorDefinitions>
      <AdditionalIncludeDirectories>$(ProjectDir)yaml-cpp\include;%(AdditionalIncludeDirectories)</AdditionalIncludeDirectories>
    </ClCompile>
  </ItemDefinitionGroup>
  <ItemGroup>
    <ClCompile Include="yaml-cpp\src\*.cpp" />
  </ItemGroup>
  <Import Project="$(VCTargetsPath)\Microsoft.Cpp.targets" />
</Project>
```

> **放 vendored 目录外的原因**：M0 的 92/92 字节审计统计 `thirdparty\yaml-cpp\**` 的文件数；工程文件若放进去会变成 93，破坏审计口径。`thirdparty\yaml-cpp.vcxproj` 是同级文件，不进入该目录。

- [ ] **Step 2: 改 `phrase-core.vcxproj`**

① 删除这一行（内联编译 yaml-cpp）：

```xml
    <ClCompile Include="..\..\thirdparty\yaml-cpp\src\*.cpp" />
```

② 在同一 `ItemGroup` 之后追加 ProjectReference：

```xml
  <ItemGroup>
    <ProjectReference Include="..\..\thirdparty\yaml-cpp.vcxproj">
      <Project>{6a1b2c3d-0003-4a0a-9e03-000000000003}</Project>
    </ProjectReference>
  </ItemGroup>
```

③ `AdditionalIncludeDirectories` 保持 `$(SolutionDir)thirdparty\yaml-cpp\include` 不变（phrase-core 自身源码仍直接 include yaml 头）。

- [ ] **Step 3: 改 `flux-phrase.sln`**

在 `phrase-core` 之后插入 yaml-cpp 工程块，并把 4 条配置映射补齐（Debug/Release × ActiveCfg/Build.0）：

```
Project("{8BC9CEB8-8B4A-11D0-8D11-00A0C91BC942}") = "yaml-cpp", "thirdparty\yaml-cpp.vcxproj", "{6A1B2C3D-0003-4A0A-9E03-000000000003}"
EndProject
```

```text
		{6A1B2C3D-0003-4A0A-9E03-000000000003}.Debug|x64.ActiveCfg = Debug|x64
		{6A1B2C3D-0003-4A0A-9E03-000000000003}.Debug|x64.Build.0 = Debug|x64
		{6A1B2C3D-0003-4A0A-9E03-000000000003}.Release|x64.ActiveCfg = Release|x64
		{6A1B2C3D-0003-4A0A-9E03-000000000003}.Release|x64.Build.0 = Release|x64
```

- [ ] **Step 4: 复跑闸门**

Run: `pwsh -NoProfile -File tools\build-and-test.ps1`
Expected: `== 40 tests, 0 failed ==`、`EXITCODE=0`；无 yaml-cpp 符号重复/未解析错误。

- [ ] **Step 5: 重跑 vendored 92/92 字节审计**

对 `thirdparty\yaml-cpp\**` 与参考仓 `F:\soft\00selfmade\rime_claude\librime\deps\yaml-cpp\**` 做逐文件字节比对（LF 归一后比较 content / trailing-newline / missing / extra 四类差异全 0），并断言文件数仍为 **92**。

参考仓只读，不写、不运行其维护链。

- [ ] **Step 6: 提交**

```bash
git add thirdparty/yaml-cpp.vcxproj src/phrase-core/phrase-core.vcxproj flux-phrase.sln
git commit -m "build(m1): split vendored yaml-cpp into its own static library"
```

---

## Task 2: flux-config 配置库（读写 + 容错）

**Files:**
- Create: `src\config\include\fluxconfig\Config.h`
- Create: `src\config\src\Config.cpp`
- Create: `src\config\config.vcxproj`
- Test: `test\test_config.cpp`（新增）

**Interfaces:**
- Consumes: `yaml-cpp.lib`（Task 1）
- Produces:
  ```cpp
  namespace fluxphrase::config {
  enum class LogLevel { kDebug = 0, kInfo = 1, kWarn = 2, kError = 3 };
  struct Config {
    int version = 1;
    LogLevel log_level = LogLevel::kError;     // 正式版默认错误级（spec §204）
    std::wstring hotkey = L"Alt+.";            // M3 消费
    std::wstring inject_mode = L"clipboard";   // M4 消费
    int panel_x = -1;                          // M3 面板位置记忆
    int panel_y = -1;
  };
  LogLevel ParseLogLevel(const std::wstring& text, bool* ok);   // 非法值 → ok=false
  const wchar_t* LogLevelName(LogLevel level);                   // "debug"/"info"/"warn"/"error"
  std::wstring DefaultConfigDir();     // %APPDATA%\FluxPhrase
  std::wstring DefaultConfigPath();    // %APPDATA%\FluxPhrase\config.yaml
  bool LoadConfig(const std::wstring& path, Config& out);  // 缺失/损坏 → false，out=默认值
  bool SaveConfig(const std::wstring& path, const Config& cfg);  // 写完+flush+close 才算成功
  bool BackupAndWriteDefault(const std::wstring& path, const Config& cfg);  // 损坏文件另存 .corrupt-<时间戳> 后写默认
  }
  ```

- [ ] **Step 1: 写失败测试**

`test\test_config.cpp`（新建）至少含 5 个用例：

```cpp
#include "harness.h"
#include "fluxconfig/Config.h"
#include <cstdio>
#include <cstring>
#include <string>

using fluxphrase::config::Config;
using fluxphrase::config::LogLevel;

namespace {
std::wstring TempPath(const wchar_t* name) {
  wchar_t buf[MAX_PATH];
  DWORD n = GetTempPathW(MAX_PATH, buf);
  return std::wstring(buf, n) + L"fluxphrase-m1-" + name;
}
}

TEST_CASE(config_defaults_when_file_absent) {
  Config cfg;
  std::wstring p = TempPath(L"absent.yaml");
  DeleteFileW(p.c_str());
  CHECK(!fluxphrase::config::LoadConfig(p, cfg));
  CHECK_EQ((int)cfg.log_level, (int)LogLevel::kError);
  CHECK_EQ(cfg.version, 1);
}

TEST_CASE(config_roundtrip_preserves_fields) {
  Config in;
  in.log_level = LogLevel::kDebug;
  in.hotkey = L"Alt+/";
  in.inject_mode = L"sendinput";
  in.panel_x = 120; in.panel_y = 340;
  std::wstring p = TempPath(L"roundtrip.yaml");
  CHECK(fluxphrase::config::SaveConfig(p, in));
  Config out;
  CHECK(fluxphrase::config::LoadConfig(p, out));
  CHECK_EQ((int)out.log_level, (int)LogLevel::kDebug);
  CHECK(out.hotkey == in.hotkey);
  CHECK(out.inject_mode == in.inject_mode);
  CHECK_EQ(out.panel_x, 120);
  CHECK_EQ(out.panel_y, 340);
  DeleteFileW(p.c_str());
}

TEST_CASE(config_invalid_log_level_falls_back_to_default) {
  std::wstring p = TempPath(L"badlevel.yaml");
  {
    FILE* f = nullptr;
    _wfopen_s(&f, p.c_str(), L"wb");
  CHECK(f != nullptr);
  if (f) { const char* s = "version: 1\nlog_level: verbose\n"; fwrite(s, 1, strlen(s), f); fclose(f); }
  Config cfg;
  CHECK(fluxphrase::config::LoadConfig(p, cfg));
  CHECK_EQ((int)cfg.log_level, (int)LogLevel::kError);   // 非法值回落默认，不崩
  DeleteFileW(p.c_str());
}

TEST_CASE(config_corrupt_file_returns_false_and_defaults) {
  std::wstring p = TempPath(L"corrupt.yaml");
  { FILE* f = nullptr; _wfopen_s(&f, p.c_str(), L"wb"); if (f) { const char* s = "\t: : [broken\n\x00\x01"; fwrite(s, 1, strlen(s), f); fclose(f); } }
  Config cfg;
  CHECK(!fluxphrase::config::LoadConfig(p, cfg));
  CHECK_EQ((int)cfg.log_level, (int)LogLevel::kError);
  DeleteFileW(p.c_str());
}

TEST_CASE(config_unknown_keys_are_ignored) {
  std::wstring p = TempPath(L"unknown.yaml");
  { FILE* f = nullptr; _wfopen_s(&f, p.c_str(), L"wb"); if (f) { const char* s = "version: 1\nlog_level: warn\nfuture_key: 42\n"; fwrite(s, 1, strlen(s), f); fclose(f); } }
  Config cfg;
  CHECK(fluxphrase::config::LoadConfig(p, cfg));
  CHECK_EQ((int)cfg.log_level, (int)LogLevel::kWarn);
  DeleteFileW(p.c_str());
}
```

> 用例必须**自带守卫**（不得读 `back[0]`、不得依赖夹具目录存在）——M0 triage T4 记录的 harness 缺陷在 M1 不修，测试自己兜住。

- [ ] **Step 2: 跑测试确认红**

Run: `pwsh -NoProfile -File tools\build-and-test.ps1`
Expected: 编译失败（`fluxconfig/Config.h` 不存在）⇒ 红。

- [ ] **Step 3: 实现 `Config.h`**

按 Interfaces 段逐字给出声明（含 `#pragma once`、`<string>` 头、`namespace fluxphrase::config { ... }`）。

- [ ] **Step 4: 实现 `Config.cpp`**

要点：

- 自实现 UTF-8 转换（**不**依赖 `phrasecore`）：
  ```cpp
  std::string ToUtf8(const std::wstring& s) {
    if (s.empty()) return std::string();
    int n = WideCharToMultiByte(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0, nullptr, nullptr);
    std::string out((size_t)n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, s.c_str(), (int)s.size(), out.data(), n, nullptr, nullptr);
    return out;
  }
  std::wstring FromUtf8(const std::string& s) {
    if (s.empty()) return std::wstring();
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    std::wstring out((size_t)n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), out.data(), n);
    return out;
  }
  ```
- `ParseLogLevel`：大小写不敏感匹配 `debug/info/warn/error`；非法 ⇒ `*ok=false` 并返回 `kError`。
- `DefaultConfigDir`：`SHGetFolderPathW(nullptr, CSIDL_APPDATA | CSIDL_FLAG_CREATE, nullptr, SHGFP_TYPE_CURRENT, buf)`；失败返回空串（调用方须处理）。
- `SaveConfig`：yaml-cpp 节点写出 `version/log_level/hotkey/inject_mode/panel_x/panel_y`；`ofstream` 二进制截断 ⇒ 写 ⇒ `flush()` ⇒ `close()` ⇒ 返回 `good()`（**与 Task 0 同款落盘纪律**）。
- `LoadConfig`：文件缺失 ⇒ `out=默认; return false`；YAML 解析抛异常或 `version != 1` ⇒ `out=默认; return false`；单个字段非法 ⇒ 该字段回落默认、整体仍 `return true`。
- `BackupAndWriteDefault`：把损坏文件 `MoveFileExW(path, path + L".corrupt-" + 时间戳, MOVEFILE_REPLACE_EXISTING)`，再写默认配置。

- [ ] **Step 5: 建 `config.vcxproj`**

复制 `src\phrase-core\phrase-core.vcxproj` 骨架，改：GUID `{6A1B2C3D-0004-4A0A-9E04-000000000004}`、RootNamespace `fluxconfig`、AdditionalIncludeDirectories = `$(ProjectDir)include;$(SolutionDir)thirdparty\yaml-cpp\include`、`PreprocessorDefinitions` 加 `YAML_CPP_STATIC_DEFINE`、ItemGroup 改 `<ClCompile Include="src\*.cpp" />` + `<ClInclude Include="include\fluxconfig\*.h" />`，并加 ProjectReference → `yaml-cpp.vcxproj`。

- [ ] **Step 6: 接入 sln + 测试工程**

- `flux-phrase.sln`：新增 `flux-config` 工程块与 4 条配置映射（GUID 段 `0004`）。
- `test\phrase-core-tests.vcxproj`：`AdditionalIncludeDirectories` 追加 `$(SolutionDir)src\config\include;$(SolutionDir)src\logging\include;$(SolutionDir)src\tray\include;`，并加 ProjectReference → `config.vcxproj`（logging/tray 在 Task 3/4 追加）。

- [ ] **Step 7: 跑测试确认绿**

Run: `pwsh -NoProfile -File tools\build-and-test.ps1`
Expected: `== 45 tests, 0 failed ==`（40 + 5），`EXITCODE=0`。

- [ ] **Step 8: 提交**

```bash
git add src/config test/test_config.cpp src/config/config.vcxproj flux-phrase.sln test/phrase-core-tests.vcxproj
git commit -m "feat(m1): config.yaml reader/writer with defaults, tolerance and corrupt-file backup"
```

---

## Task 3: flux-logging 日志库（分级 + 滚动）

**Files:**
- Create: `src\logging\include\fluxlogging\Logging.h`
- Create: `src\logging\src\Logging.cpp`
- Create: `src\logging\logging.vcxproj`
- Test: `test\test_logging.cpp`（新增）

**Interfaces:**
- Consumes: 无（纯标准库 + Win32 时间/文件 API，不依赖 yaml-cpp）
- Produces:
  ```cpp
  namespace fluxphrase::logging {
  enum class Level { kDebug = 0, kInfo = 1, kWarn = 2, kError = 3 };
  bool ParseLevel(const std::wstring& text, Level* out);
  std::wstring DefaultLogDir();    // %LOCALAPPDATA%\FluxPhrase\logs
  std::wstring DefaultLogPath();   // ...\fluxphrase.log
  class Logger {
   public:
    Logger();
    ~Logger();
    bool Open(const std::wstring& path, Level min_level,
              std::size_t max_bytes = 5u * 1024u * 1024u, int keep = 3);
    void SetMinLevel(Level level);
    Level min_level() const;
    void Write(Level level, const std::wstring& message);
    void Close();
    const std::wstring& path() const;
   private:
    std::wstring path_;
    Level min_level_ = Level::kError;
    std::size_t max_bytes_ = 5u * 1024u * 1024u;
    int keep_ = 3;
    std::mutex mutex_;
  };
  }
  ```

- [ ] **Step 1: 写失败测试**

`test\test_logging.cpp`（新建）至少含 4 个用例：

```cpp
TEST_CASE(logging_filters_below_min_level) {
  std::wstring p = TempPath(L"log-filter.log");
  fluxphrase::logging::Logger lg;
  CHECK(lg.Open(p, fluxphrase::logging::Level::kError));
  lg.Write(fluxphrase::logging::Level::kInfo, L"这条不应出现");
  lg.Write(fluxphrase::logging::Level::kError, L"这条应该出现");
  lg.Close();
  std::string bytes = ReadAllBytes(p);
  CHECK(bytes.find("这条不应出现") == std::string::npos);
  CHECK(bytes.find("这条应该出现") != std::string::npos);
  DeleteFileW(p.c_str());
}

TEST_CASE(logging_writes_utf8_chinese) {
  std::wstring p = TempPath(L"log-utf8.log");
  fluxphrase::logging::Logger lg;
  CHECK(lg.Open(p, fluxphrase::logging::Level::kDebug));
  lg.Write(fluxphrase::logging::Level::kInfo, L"启动成功");
  lg.Close();
  std::string bytes = ReadAllBytes(p);
  CHECK(bytes.find("启动成功") != std::string::npos);   // UTF-8 字节
  DeleteFileW(p.c_str());
}

TEST_CASE(logging_rotates_when_exceeding_max_bytes) {
  std::wstring p = TempPath(L"log-roll.log");
  fluxphrase::logging::Logger lg;
  CHECK(lg.Open(p, fluxphrase::logging::Level::kDebug, /*max_bytes=*/128, /*keep=*/2));
  for (int i = 0; i < 50; ++i) lg.Write(fluxphrase::logging::Level::kInfo, L"0123456789abcdef0123456789abcdef");
  lg.Close();
  CHECK(FileExists(p + L".1"));                        // 已滚动
  DeleteFileW(p.c_str());
  DeleteFileW((p + L".1").c_str());
  DeleteFileW((p + L".2").c_str());
}

TEST_CASE(logging_creates_missing_directory) {
  std::wstring dir = TempPath(L"logdir-sub\\");
  RemoveDirectoryW(TempPath(L"logdir-sub").c_str());
  std::wstring p = dir + L"a.log";
  fluxphrase::logging::Logger lg;
  CHECK(lg.Open(p, fluxphrase::logging::Level::kInfo));
  lg.Write(fluxphrase::logging::Level::kInfo, L"x");
  lg.Close();
  CHECK(FileExists(p));
  DeleteFileW(p.c_str());
  RemoveDirectoryW(TempPath(L"logdir-sub").c_str());
}
```

（`TempPath` / `ReadAllBytes` / `FileExists` 为本文件内的小助手；`ReadAllBytes` 用 `std::ifstream` + `istreambuf_iterator` 实现。）

- [ ] **Step 2: 跑测试确认红**

Run: `pwsh -NoProfile -File tools\build-and-test.ps1`
Expected: 编译失败 ⇒ 红。

- [ ] **Step 3: 实现 `Logging.h` / `Logging.cpp`**

要点：

- 行格式：`2026-12-03 20:30:00.123 [INFO] message`（本地时间，`GetLocalTime`；级别名大写）。
- 写入用 UTF-8（无 BOM）字节，追加模式（`std::ios::binary | std::ios::app`）。
- `Open` 时创建父目录（`CreateDirectoryW` 逐级）。
- 滚动：写前判断「当前文件大小 + 本行字节数 > max_bytes」⇒ 轮转：`path` → `path.1` → `path.2` → … → 超过 `keep` 的最旧文件删除（`DeleteFileW`）。轮转用 `MoveFileExW(..., MOVEFILE_REPLACE_EXISTING)`。
- `Write` 加 `std::lock_guard` 保护（`std::mutex`）。
- `Open` 失败（路径不可写）⇒ 返回 false，**不得抛异常**（app 层据此降级为无日志运行）。

- [ ] **Step 4: 建 `logging.vcxproj` 并接入 sln / 测试工程**

复制 phrase-core 骨架改：GUID `{6A1B2C3D-0005-4A0A-9E05-000000000005}`、RootNamespace `fluxlogging`、Include `$(ProjectDir)include`（**不需要** yaml-cpp include）、`<ClCompile Include="src\*.cpp" />`；sln 新增工程块 + 4 条配置映射；测试工程追加 ProjectReference → `logging.vcxproj`。

- [ ] **Step 5: 跑测试确认绿**

Run: `pwsh -NoProfile -File tools\build-and-test.ps1`
Expected: `== 49 tests, 0 failed ==`（45 + 4），`EXITCODE=0`。

- [ ] **Step 6: 提交**

```bash
git add src/logging test/test_logging.cpp src/logging/logging.vcxproj flux-phrase.sln test/phrase-core-tests.vcxproj
git commit -m "feat(m1): leveled rolling file logger with UTF-8 output"
```

---

## Task 4: flux-tray 托盘 / 单实例库（Win32 集成）

**Files:**
- Create: `src\tray\include\fluxtray\Tray.h`
- Create: `src\tray\src\Tray.cpp`
- Create: `src\tray\tray.vcxproj`
- Test: `test\test_tray.cpp`（新增）

**Interfaces:**
- Consumes: 无（纯 Win32）
- Produces:
  ```cpp
  namespace fluxphrase::tray {
  extern const wchar_t* const kSingleInstanceMutexName;   // L"Local\\FluxPhrase.SingleInstance.v1"
  enum class MenuCommand : int { kOpenManager = 1001, kOpenSettings = 1002, kExit = 1003 };
  class SingleInstanceGuard {
   public:
    bool Acquire(std::wstring* error);   // false = 已有实例在跑
    void Release();
    ~SingleInstanceGuard();
   private:
    HANDLE handle_ = nullptr;
  };
  HICON CreateAppIcon(int size);          // 运行时生成的占位图标（GDI）
  class TrayIcon {
   public:
    bool Add(HWND owner, UINT callback_message, std::wstring* error);
    bool Remove();
    void ShowContextMenu(HWND owner, HWND foreground);
   private:
    NOTIFYICONDATAW data_{};
    bool added_ = false;
  };
  }
  ```

- [ ] **Step 1: 写失败测试**

`test\test_tray.cpp`（新建）至少含 2 个用例：

```cpp
TEST_CASE(tray_second_acquire_fails_while_first_holds) {
  fluxphrase::tray::SingleInstanceGuard g1, g2;
  std::wstring err;
  CHECK(g1.Acquire(&err));                 // 第一个拿到
  CHECK(!g2.Acquire(&err));                // 第二个必须失败（ERROR_ALREADY_EXISTS）
  CHECK(!err.empty());                     // 失败必须给出原因
  g1.Release();
}

TEST_CASE(tray_acquire_succeeds_after_release) {
  fluxphrase::tray::SingleInstanceGuard g1, g2;
  std::wstring err;
  CHECK(g1.Acquire(&err));
  g1.Release();
  CHECK(g2.Acquire(&err));                 // 释放后可再获取（证明不是永久占用）
  g2.Release();
}
```

- [ ] **Step 2: 跑测试确认红**

Run: `pwsh -NoProfile -File tools\build-and-test.ps1`
Expected: 编译失败 ⇒ 红。

- [ ] **Step 3: 实现 `Tray.h` / `Tray.cpp`**

要点：

- `Acquire`：`CreateMutexW(nullptr, TRUE, kSingleInstanceMutexName)`；`GetLastError() == ERROR_ALREADY_EXISTS` ⇒ 关闭句柄、写 `error`（含错误码与含义）、返回 false；否则保留句柄、返回 true。
- `Release`：`CloseHandle(handle_)` 并置空；析构自动调用。
- `CreateAppIcon(size)`：`CreateDIBSection` 32bpp top-down 位图 → 用 GDI 填品牌色矩形 + 白字 `F` → **逐像素把 alpha 置 0xFF**（GDI 不写 alpha，否则图标全透明）→ `CreateIconIndirect`（`hbmMask` 用 1bpp 全 0 位图＝全不透明）→ 释放临时位图。
  ```cpp
  // alpha 修正（GDI 不写 alpha 通道，缺省会整块透明）
  uint32_t* px = static_cast<uint32_t*>(bits);
  for (int i = 0; i < size * size; ++i) px[i] = (px[i] & 0x00FFFFFFu) | 0xFF000000u;
  ```
- `TrayIcon::Add`：填 `NOTIFYICONDATAW`（`cbSize`、`hWnd`、`uID=1`、`uFlags=NIF_ICON|NIF_MESSAGE|NIF_TIP`、`uCallbackMessage`、`hIcon`）⇒ `Shell_NotifyIconW(NIM_ADD, &data_)`；返回 false 时写 `error`。
- `TrayIcon::ShowContextMenu`：`CreatePopupMenu` + `AppendMenuW(MF_STRING|MF_GRAYED, kOpenManager, L"管理编辑器")` + `AppendMenuW(MF_STRING|MF_GRAYED, kOpenSettings, L"设置")` + `AppendMenuW(MF_STRING, kExit, L"退出")` + `SetForegroundWindow(owner)` + `TrackPopupMenuEx(TPM_RIGHTBUTTON|TPM_RETURNCMD|TPM_NONOTIFY, ...)` + `EndMenu()`；返回被选中的 `MenuCommand`（取消 ⇒ 返回 `std::nullopt` 语义，用 `int` 传 -1 表示取消）。

- [ ] **Step 4: 建 `tray.vcxproj` 并接入 sln / 测试工程**

复制 phrase-core 骨架改：GUID `{6A1B2C3D-0006-4A0A-9E06-000000000006}`、RootNamespace `fluxtray`、Include `$(ProjectDir)include`、`<ClCompile Include="src\*.cpp" />`；链接库加 `shell32.lib`（`Shell_NotifyIcon`）与 `gdi32.lib`；sln 新增工程块 + 4 条配置映射；测试工程追加 ProjectReference → `tray.vcxproj`。

- [ ] **Step 5: 跑测试确认绿**

Run: `pwsh -NoProfile -File tools\build-and-test.ps1`
Expected: `== 51 tests, 0 failed ==`（49 + 2），`EXITCODE=0`。

- [ ] **Step 6: 提交**

```bash
git add src/tray test/test_tray.cpp src/tray/tray.vcxproj flux-phrase.sln test/phrase-core-tests.vcxproj
git commit -m "feat(m1): named-mutex single instance guard and tray icon wrapper"
```

---

## Task 5: fluxphrase-app 可执行程序（消息循环 + 托盘宿主）

**Files:**
- Create: `src\app\src\main.cpp`
- Create: `src\app\src\TrayHost.h`
- Create: `src\app\src\TrayHost.cpp`
- Create: `src\app\fluxphrase-app.vcxproj`
- Modify: `flux-phrase.sln`
- Modify: `tools\build-and-test.ps1`（打印 app exe 路径；仍以测试退出码为准）

**Interfaces:**
- Consumes: `flux-config`（Config）、`flux-logging`（Logger）、`flux-tray`（SingleInstanceGuard / TrayIcon / CreateAppIcon）
- Produces: `build\Release\FluxPhrase.exe`（无参数运行；`--help` 输出用法并退出 0）

- [ ] **Step 1: 写 `TrayHost.h` / `TrayHost.cpp`**

职责：创建隐藏消息窗口（`WS_OVERLAPPED`，**不** `WS_VISIBLE`）、注册托盘图标、弹出菜单并分发命令、处理 `WM_TASKBARCREATED`（Explorer 重启后重新 `NIM_ADD`）、`WM_DESTROY` ⇒ `PostQuitMessage`。

关键点：

```cpp
namespace {
constexpr UINT kTrayCallbackMessage = WM_APP + 1;
constexpr int kTrayIconId = 1;
}

bool TrayHost::Start(std::wstring* error) {
  WNDCLASSEXW wc{};
  wc.cbSize = sizeof(wc);
  wc.lpfnWndProc = &TrayHost::WndProc;
  wc.hInstance = GetModuleHandleW(nullptr);
  wc.lpszClassName = L"FluxPhraseTrayHost";
  if (!RegisterClassExW(&wc)) { *error = L"RegisterClassExW 失败"; return false; }
  hwnd_ = CreateWindowExW(0, L"FluxPhraseTrayHost", L"FluxPhrase", WS_OVERLAPPED,
                          0, 0, 0, 0, nullptr, nullptr, wc.hInstance, this);
  if (!hwnd_) { *error = L"CreateWindowExW 失败"; return false; }
  icon_ = fluxphrase::tray::CreateAppIcon(32);
  if (!icon_) { *error = L"CreateAppIcon 失败"; return false; }
  if (!tray_.Add(hwnd_, kTrayCallbackMessage, error)) return false;
  return true;
}
```

- [ ] **Step 2: 写 `main.cpp`（WinMain）**

顺序固定（**单实例最先**，否则第二实例会先建目录/写文件）：

```cpp
int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
  using namespace fluxphrase;
  // 1) 单实例
  tray::SingleInstanceGuard guard;
  std::wstring err;
  if (!guard.Acquire(&err)) {
    // 已有实例：静默退出（退出码 0），并把原因写进日志
    return 0;
  }
  // 2) 配置
  config::Config cfg;
  std::wstring cfg_path = config::DefaultConfigPath();
  bool loaded = config::LoadConfig(cfg_path, cfg);
  if (!loaded) {
    if (GetFileAttributesW(cfg_path.c_str()) != INVALID_FILE_ATTRIBUTES) {
      config::BackupAndWriteDefault(cfg_path, cfg);   // 损坏：备份后写默认
    } else {
      config::SaveConfig(cfg_path, cfg);              // 缺失：写默认
    }
  }
  // 3) 日志（级别来自配置；默认 error）
  logging::Logger logger;
  logging::Level level = logging::Level::kError;
  { bool ok = false; logging::Level l = logging::Level::kError;
    if (logging::ParseLevel(config::LogLevelName(cfg.log_level), &ok) && ok) level = l; }
  logger.Open(logging::DefaultLogPath(), level);
  logger.Write(level, L"FluxPhrase 启动，单实例已获取");
  // 4) 托盘宿主 + 消息循环
  TrayHost host;
  if (!host.Start(&err)) {
    logger.Write(logging::Level::kError, L"托盘宿主启动失败: " + err);
    return 3;
  }
  logger.Write(level, L"托盘图标已注册");
  int rc = host.Run();
  logger.Write(level, L"FluxPhrase 退出");
  return rc;
}
```

- [ ] **Step 3: 建 `fluxphrase-app.vcxproj`**

复制 `test\phrase-core-tests.vcxproj` 骨架改：GUID `{6A1B2C3D-0007-4A0A-9E07-000000000007}`、RootNamespace `fluxphraseapp`、`<ClCompile Include="src\*.cpp" />`、**`SubSystem=Windows`** + `<EntryPointName>wWinMainCRTStartup</EntryPointName>`、AdditionalIncludeDirectories 追加 `$(SolutionDir)src\config\include;$(SolutionDir)src\logging\include;$(SolutionDir)src\tray\include`、PreprocessorDefinitions 加 `YAML_CPP_STATIC_DEFINE`、链接库加 `shell32.lib;gdi32.lib;user32.lib`，ProjectReference 引用 `flux-config` / `flux-logging` / `flux-tray`（**不**引用 phrase-core：M1 用不到短语库，M2 再接）。

- [ ] **Step 4: 接入 sln + 扩展构建脚本**

- `flux-phrase.sln`：新增 `fluxphrase-app` 工程块 + 4 条配置映射。
- `tools\build-and-test.ps1`：构建后追加一行打印 app 产物路径（**不改变退出码语义**：仍以测试 exe 的退出码为准）：
  ```powershell
  $app = Join-Path $repoRoot "build\$Configuration\FluxPhrase.exe"
  Write-Host "APP: $app (exists=$(Test-Path $app))"
  ```

- [ ] **Step 5: 跑构建 + 测试确认绿**

Run: `pwsh -NoProfile -File tools\build-and-test.ps1`
Expected: `== 51 tests, 0 failed ==`、`EXITCODE=0`，并打印 `APP: ...FluxPhrase.exe (exists=True)`。

- [ ] **Step 6: 提交**

```bash
git add src/app flux-phrase.sln tools/build-and-test.ps1
git commit -m "feat(m1): tray-resident app host with message loop and config-driven log level"
```

---

## Task 6: 真机验收（M1 四项验收 + 资源预算）+ M1 报告

**Files:**
- Create: `tools\m1-acceptance.ps1`
- Create: `docs\reports\M1-report.md`
- Test: 真机（本机执行）

**Interfaces:**
- Consumes: Task 5 产出的 `build\Release\FluxPhrase.exe`
- Produces: `docs\reports\M1-report.md`（对标 `docs\reports\M0-report.md` 结构）

- [ ] **Step 1: 写 `tools\m1-acceptance.ps1`（只读用户数据、只写自有目录）**

脚本须做 6 件事，每步打印 `[PASS]/[FAIL]` 与原始证据，末尾汇总并以退出码反映结果：

1. **托盘常驻**：启动 `build\Release\FluxPhrase.exe` ⇒ 进程存活 ⇒ 日志出现 `托盘图标已注册`（`Shell_NotifyIcon` 返回 TRUE 才写该行）。
2. **二次启动不多开**：再次启动同一 exe ⇒ 退出码 0 ⇒ `Get-Process FluxPhrase` 计数仍为 1 ⇒ 日志新增「检测到已有实例」行。
3. **改配置重启生效**：把 `config.yaml` 的 `log_level` 改为 `info` ⇒ 结束进程 ⇒ 重启 ⇒ 日志出现 `INFO` 级行；改回 `error` ⇒ 重启 ⇒ `INFO` 行**不再**出现（反向对照 = 鉴别力）。
4. **日志按级别输出**：`%LOCALAPPDATA%\FluxPhrase\logs\fluxphrase.log` 内 `[DEBUG]/[INFO]/[WARN]/[ERROR]` 与配置级别一致。
5. **空闲工作集 ≤ 20 MB**：托盘常驻 10 分钟后 `Get-Process FluxPhrase` 的 `WorkingSet64` ≤ `20 * 1024 * 1024` 字节（实测值写进报告）。
6. **退出路径**：向隐藏窗口 `PostMessage(WM_CLOSE)` ⇒ 进程退出 ⇒ 日志出现 `FluxPhrase 退出`。

> 已知坑：**抓屏取证不得在影刀虚拟桌面进行**（那不是真实画面）；托盘图标存在的**程序化证据**以上述 1/2 步为准，像素证据（截图）可选，且只能在 Default 桌面取。

- [ ] **Step 2: 执行验收**

Run: `pwsh -NoProfile -File tools\m1-acceptance.ps1`
Expected: 6 项全 `[PASS]`；日志留盘 `build\m1-acceptance.log`。

- [ ] **Step 3: 写 `docs\reports\M1-report.md`**

结构对标 M0 报告：§1 运行环境 / §2 测试计数（抄最终 `== N tests, M failed ==`）/ §3 资源预算实测（工作集 + exe 体积）/ §4 托盘与单实例验收（6 项逐项证据）/ §5 日志与配置验收（级别对照表）/ §6 判别力证明（Task 0 变异红跑 + 本轮配置级别反向对照）/ §7 验收清单（对照 v2 §7 M1 验收逐项勾选）/ §8 阻塞与待验证。

**数字必须盘上回读后抄写**（不得从本计划或摘要里抄）。

- [ ] **Step 4: 提交**

```bash
git add tools/m1-acceptance.ps1 docs/reports/M1-report.md
git commit -m "test(m1): real-machine acceptance for tray, single instance, config and logging"
```

---

## Task 7: M1 收口（交接 + 台账）

**Files:**
- Create: `docs\handoff-m1-2026-12-03.md`
- Modify: `docs\handoff-m0-2026-12-03.md`（追加「M1 开工续记」节；修正 §7.1 分支处置的实际盘上状态）

**Interfaces:**
- Consumes: Task 0–6 全部产出与实测数字
- Produces: `docs\handoff-m1-2026-12-03.md`（自含全文：新会话只读它即可掌握现状）

- [ ] **Step 1: 写 `docs\handoff-m1-2026-12-03.md`**

必含章节（逐字口径照 M0 交接）：背景与目标 / 完成状态 / 提交链锚点（短 sha + 全 sha）/ 设计与实现要点 / 已验证 vs 推断 vs 未验证 / 证据地图（全路径）/ 残留与后续 / 工具坑 / 接力指引。

- [ ] **Step 2: 追加 M0 交接的续记节**

在 `docs\handoff-m0-2026-12-03.md` 末尾追加 `## 10. M1 续记（2026-12-03）`，写明：分支处置的实际盘上状态（`main` 已建于 `b9297ed`）、本轮 M1 计划路径与授权项、提交链新锚点。

- [ ] **Step 3: 复跑终验**

Run: `pwsh -NoProfile -File tools\build-and-test.ps1`
Expected: `== 51 tests, 0 failed ==`、`EXITCODE=0`。

- [ ] **Step 4: 提交**

```bash
git add docs/handoff-m1-2026-12-03.md docs/handoff-m0-2026-12-03.md
git commit -m "docs(m1): closeout handoff for tray, single instance, config and logging milestone"
```

---

## 自审记录（写计划时已执行）

1. **spec 覆盖**：v2 §7 M1 四项（托盘/单实例/config.yaml/日志框架）分别落在 Task 4、Task 4、Task 2、Task 3；M1 四条验收（常驻托盘/二次启动不多开/改配置重启生效/日志按级别）落在 Task 6 的 6 步；§8 资源预算落 Task 6 第 5 步。Task 0 覆盖 M0 遗留 M1/M3/M5。
2. **占位符扫描**：全文无 TBD/TODO；每个代码步骤都给出实际代码或精确到行的改写指令；无「类似 Task N」式引用（Task 2/3/4 的工程文件统一以「复制 phrase-core.vcxproj 骨架并逐项改」的清单形式给出全部差异项）。
3. **类型一致性**：`Config.log_level` 用 `config::LogLevel`；`Logger::Open` 用 `logging::Level`；两者是**不同枚举**（config 只描述配置值，logging 是运行时阈值），Task 5 的转换代码显式桥接，命名不冲突。
4. **依赖方向**：无环——`yaml-cpp` ← `phrase-core` / `flux-config`；`flux-config`/`flux-logging`/`flux-tray` 互不依赖；`fluxphrase-app` → 三者；`phrase-core-tests` → `phrase-core` + 三者。`phrase-core` 仍是纯库。
5. **判定强度**：每个新用例都有反向对照（非法级别回落、释放后可再获取、级别过滤不写低级别、滚动产生 `.1`、损坏文件返回 false 并备份），无「只跑一次就绿」的用例。
6. **风险点已知**：① 托盘/单实例的**真机**行为只有 Task 6 能证明，单测只覆盖可测缝；② Explorer 重启（`WM_TASKBARCREATED`）路径无自动化用例，只做代码实现 + 人工可验；③ 工作集 ≤20 MB 需托盘常驻 10 分钟实测，脚本须真实等待，不允许缩短窗口后报喜。

---

## 执行方式（保存后二选一）

1. **子代理驱动（推荐，沿用 M0 方式）**：每个 Task 派 1 个 worker 实施 + 1 个 verifier 审查；控制器只做派工与门禁，不亲自改产品代码。
2. **本会话内联执行**：用 executing-plans 分批推进，每批结束设检查点。

开工前置条件（两条都必须满足）：

- 用户明确授权开工 M1（本计划含 R1–R4 计划修订授权，授权即生效）；
- 新分支 `m1-tray-config` 从 `main`（= `b9297ed`）拉出：`git switch -c m1-tray-config main`（`m0-phrase-core` 保留不动）。
