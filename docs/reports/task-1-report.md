# Task 1 报告：工程骨架 + 工具链 + 测试 harness（独立编译闸门）

Status: **DONE**
日期: 2026-12-03
分支: m0-phrase-core

## 实现了什么

严格按 brief 完成全部 9 个 Step，所有精确值（路径、GUID、编译开关、命令、提交 message）逐字保留，无任何改写：

1. **Step 1 工具链检测**：vswhere 检测到 `C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools`（Visual Studio 生成工具 2026，18.7.11919.86），MSBuild.exe 存在（True）。非 VS2019，故 v143 保留原值，未触发 v142 回退。
2. **Step 2 首提交**：`git init` 安全重初始化（no-op）；user.name=kizemo 已配置，未写任何 git config；`git add docs` + 精确 message 提交 → **7bb0e8f**（2 文件：v2 设计 + M0 计划）。根目录原稿「FluxPhrase-Development-Plan.md」不在 brief 的 add 列表内，保持未跟踪。
3. **Step 3**：`.gitignore` 逐字写入（6 行）。
4. **Step 4 vendoring**：robocopy 只读复制 rime_claude 的 yaml-cpp include/src → thirdparty/yaml-cpp/。两次 robocopy 退出码均 1（≤7 = 成功）。`src\*.cpp` 计数 = **29**，符合预期。include 37 文件、src 另有 21 个 .h（含 contrib 子目录，/E 全量复制；contrib 的 2 个 cpp 不参与编译，因 ClCompile 通配符非递归——与 brief 一致）。源仓库全程只读，未修改/未在其中运行任何东西。
5. **Step 5**：harness.h / main.cpp / testutil.h / Utf8.h / Version.h / PhraseCore.cpp / test_smoke.cpp / build-and-test.ps1 全部逐字写入。
6. **Step 6 RED**：见下方 TDD 证据。
7. **Step 7**：flux-phrase.sln（Tab 缩进已字节级验证：1-tab 行 8、2-tab 行 12）+ 两个 vcxproj 逐字写入。GUID：phrase-core {6A1B2C3D-0001-4A0A-9E01-000000000001}、tests {6A1B2C3D-0002-4A0A-9E02-000000000002}、SolutionGuid {6A1B2C3D-0000-4A0A-9E00-000000000000}；ProjectReference 内小写 {6a1b2c3d-0001-...} 逐字保留。PlatformToolset=v143、/MT(d)、stdcpp17、Level4、YAML_CPP_STATIC_DEFINE、wmainCRTStartup 等全部原值。
8. **Step 8 GREEN**：见下方 TDD 证据。phrase-core 独立编译通过 = **R9 闸门首次达成**。
9. **Step 9 提交**：`git add .gitignore tools flux-phrase.sln src test thirdparty` + 精确 message → **806af15**（104 文件，11806 插入）。提交后 git status 仅剩原稿未跟踪。

### 编码处理（唯一的非 brief 明文决定，属编码细节而非内容改动）

系统 ACP=936（GBK），brief 编译开关无 /utf-8。含中文的 4 个文件（test\main.cpp、src\phrase-core\include\phrasecore\Version.h、test\test_smoke.cpp、tools\build-and-test.ps1）以 **UTF-8 with BOM** 落盘（内容与 brief 逐字一致，仅前置 EF BB BF）。理由：无 BOM 时 MSVC 按 GBK 解析，test_smoke.cpp 的宽字符串字面量 `L"你好，FluxPhrase！αβγ"` 会变成 mojibake——roundtrip 测试仍会「通过」但验证的是错误行为，违反「测试真验证行为」。BOM 已字节级复核（4/4 True）；构建输出无任何 C4819 编码警告，佐证解析正确。其余纯 ASCII 文件无 BOM。git autocrlf=true，LF 落盘、入库规范化，属仓库既有行为。

## 测了什么、结果如何

- 完整入口 `pwsh -NoProfile -File tools\build-and-test.ps1`（Release|x64）：MSBuild 编译 phrase-core.lib（PhraseCore.cpp + 29 个 yaml-cpp cpp）与 phrase-core-tests.exe，随后运行测试。
- 测试输出（逐字）：
  ```
  [RUN ] smoke_utf8_roundtrip
  [ OK ] smoke_utf8_roundtrip
  [RUN ] smoke_version_anchor
  [ OK ] smoke_version_anchor
  [RUN ] smoke_fixture_root
  [ OK ] smoke_fixture_root
  == 3 tests, 0 failed ==
  ```
- **EXITCODE=0**。3/3 通过，测试输出干净无杂音。
- 产物：`build\Release\phrase-core.lib`、`build\Release\phrase-core-tests.exe`（build/ 已被 .gitignore 忽略，未入库）。
- 测试真实性：roundtrip 走真实 Win32 MultiByteToWideChar/WideCharToMultiByte；version anchor 真实链接静态库符号（证明 lib 非空、ProjectReference 生效）；fixture root 验证 wmain argv 传递的全局变量。无 mock。

## TDD 证据

### RED（Step 6，实现 sln/工程之前）

命令：`pwsh -NoProfile -File tools\build-and-test.ps1`（cwd = 仓库根）

输出（逐字）：
```
MSBUILD : error MSB1009: 项目文件不存在。
开关:F:\soft\00selfmade\fluxphrase\flux-phrase.sln
EXITCODE=1
```

为何该失败是预期的：此时 Step 5 已写好驱动脚本与全部源码，但 Step 7 的 sln/vcxproj 尚未创建。MSBuild 找不到解决方案文件报 MSB1009、非零退出——正是 brief Step 6 定义的 bootstrap 红，证明驱动脚本的失败路径真实有效（不是恒绿装置）。

### GREEN（Step 8，sln/工程写入之后）

命令：`pwsh -NoProfile -File tools\build-and-test.ps1`（cwd = 仓库根）

关键输出（逐字节选）：
```
  phrase-core.vcxproj -> F:\soft\00selfmade\fluxphrase\build\Release\phrase-core.lib
  main.cpp
  test_smoke.cpp
  phrase-core-tests.vcxproj -> F:\soft\00selfmade\fluxphrase\build\Release\phrase-core-tests.exe
[RUN ] smoke_utf8_roundtrip
[ OK ] smoke_utf8_roundtrip
[RUN ] smoke_version_anchor
[ OK ] smoke_version_anchor
[RUN ] smoke_fixture_root
[ OK ] smoke_fixture_root
== 3 tests, 0 failed ==
EXITCODE=0
```

与 brief Step 8 预期逐条吻合：退出码 0、三个 `[ OK ]`、末行 `== 3 tests, 0 failed ==`。

## 变更文件清单

提交 7bb0e8f（Step 2）：
- docs/fluxphrase-development-plan-v2.md（既有文件入库）
- docs/plan-m0-phrase-core-2026-12-03.md（既有文件入库）

提交 806af15（Step 9，104 文件）：
- .gitignore
- flux-phrase.sln
- tools/build-and-test.ps1
- src/phrase-core/phrase-core.vcxproj
- src/phrase-core/include/phrasecore/Utf8.h
- src/phrase-core/include/phrasecore/Version.h
- src/phrase-core/src/PhraseCore.cpp
- test/phrase-core-tests.vcxproj
- test/harness.h
- test/main.cpp
- test/testutil.h
- test/test_smoke.cpp
- thirdparty/yaml-cpp/include/**（37 文件）
- thirdparty/yaml-cpp/src/**（29 cpp + 21 h + contrib 4 文件）

未入库（按 brief）：根目录原稿「FluxPhrase-Development-Plan.md」（不在任何 add 列表）、build/（被忽略）、.superpowers/（自忽略，本报告除外）。

## 自审发现

1. **完整性**：brief Files 列表 12 个 Create + 1 个 Copy 全部落实；Produces 接口（Utf8ToWide/WideToUtf8 inline、PhraseCoreVersion、TEST_CASE/CHECK/CHECK_EQ、g_fixtureRoot extern、testutil 四函数、构建入口退出码语义）全部按规格产出。无遗漏。
2. **工具链关键事实（后续任务须知）**：`-latest` 选中的是 VS2026 BuildTools（仅装 v145/MSVC 14.51），但其 MSBuild **自动从并排的 VS2022 BuildTools（17.14，MSVC 14.44.35207）解析 v143 工具集**——构建警告路径证实实际编译器来自 VS2022 实例。因此 brief 的脚本与 v143 原值完全兼容，无需任何回退/改写。**隐含依赖：VS2022 BuildTools 必须保持安装**；若被卸载，v143 将解析失败（届时需控制器裁决 v145 回退或重装 v143）。
3. **质量**：代码逐字来自 brief，无顺手改动；yaml-cpp 源样 vendoring，未修其任何「bug」。
4. **纪律**：未改任何 git config（本地/全局）；未创建/改名分支；rime_claude 只读；.superpowers/ 除本报告外零写入；未安装任何软件；未越范围做其他任务的事。
5. **测试鉴别力说明**：smoke 测试验证真实行为（见上）。编码正确性由 BOM 字节级验证 + 零 C4819 警告佐证（roundtrip 测试本身对 mojibake 不具鉴别力，故用字节证据补强）。
6. **构建警告（非阻塞，记录在案）**：6 条警告全部来自 vendored yaml-cpp 自身代码在 /W4 下的固有行为——binary.cpp(88/90/92) C4244 ×3、emitterutils.cpp(224) 实例化 std::pair 触发的 utility(274) C4244 ×2、emitterstate.h(185) C4702 ×1。**phrase-core 与 test 自有代码零警告**。brief 未设 TreatWarningsAsErrors 也未给第三方警告抑制开关，故按原值保留、不压制、不改第三方源（改了就违反「只改名字/类型名」的 vendoring 纪律与 YAGNI）。测试输出本身干净。

## 问题或顾虑

1. （低）yaml-cpp 的 6 条 /W4 警告会在每次完整重建时出现，属第三方固有噪声；后续任务若嫌噪，需控制器批准加第三方警告抑制（如 ExternalIncludeDirectories 或 /external:W0），本任务未擅自加。
2. （低）v143 依赖并排 VS2022 BuildTools 的存在（见自审 2）。当前环境满足，brief 原值可用；环境变化时需重新裁决。
3. （信息）test\fixtures 目录尚不存在（Task 1 无夹具需求）；驱动脚本已把该路径作为 argv[1] 传入，smoke_fixture_root 只验证非空，后续任务建夹具目录即可无缝衔接。
4. （信息）git 的 LF→CRLF warning 是 autocrlf=true 的既有行为，非错误。