# FluxPhrase M0 实施计划：phrase-core 短语核心库

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 交付 M0——独立可编译的 `phrase-core` C++ 静态库（Fluxing 兼容 codec + 富模型 + library.yaml 持久化 + 搜索排序 + 双向导入导出转换器），配套格式说明文档、超集容忍度闸门定案、提取边界盘点与 M0 测试报告。

**Architecture:** 纯库、无 UI、无 IPC/rime 依赖。Fluxing 的 YAML 加载/保存函数**逐字移植**（含全部 quirk），保证行为级兼容；FluxPhrase 富模型自用 `library.yaml`（yaml-cpp 解析）；两端互通靠导入导出转换器（超集存储静态推断不容忍，M0 夹具闸门实证定案）。测试用自制最小 harness（零网络依赖），每任务 TDD（红→绿）+ 独立 git 提交。

**Tech Stack:** C++17 / MSVC v143 x64 / MSBuild（flux-phrase.sln + 2 个 vcxproj）/ yaml-cpp（vendored 自 rime_claude，29 个 src/*.cpp 直接编进 phrase-core.lib）/ Win32（MultiByteToWideChar、WideCharToMultiByte、CopyFileW、FindFirstFileW、GetFileAttributesW）/ PowerShell 7 驱动脚本 / git。

**Spec:** `F:\soft\00selfmade\fluxphrase\docs\fluxphrase-development-plan-v2.md`（已批准订正版）。本计划覆盖其 §7 M0 全部 6 项 + 验收；M1–M7 另出计划。

## Global Constraints

以下精确值逐字来自 spec §8（资源与性能预算·硬验收）：

- 空闲常驻工作集 ≤ 20 MB（托盘常驻 10 分钟后任务管理器/性能计数器）
- 面板唤起峰值工作集 ≤ 50 MB（唤起+搜索操作期间峰值）
- 分发包体积：绿色 exe ≤ 10 MB；安装包 ≤ 15 MB（产物实测）
- 运行依赖：零第三方运行时（VC++ 运行库静态链接或随包；干净虚拟机验证）
- 热键→面板可见 ≤ 200 ms（计时日志）
- 搜索过滤响应 ≤ 50 ms @ 5,000 条短语（基准夹具）
- 长稳：常驻 24h 工作集增长 ≤ 5 MB（长稳测试）
- 设计规模假设：5,000 条短语、50 个分类（线性模糊搜索在此规模足够；超出再议索引，P2）
- M0 阶段实际生效的闸门：**搜索 ≤ 50 ms @ 5,000 条**（Task 5 性能冒烟）与**零第三方运行时**（/MT 静态链接）；其余指标 M5 实测。超标即阻塞，不静默放宽（§12.6）。

以下守则逐字来自 spec §12（Agent 执行守则）：

1. **rime_claude 仓库只读**：只提取/复制代码出来，禁止在该仓库内修改、提交、运行其维护链。
2. 优先复用 Fluxing 资产（§5 来源列）；禁止封装 Espanso/Lintalist/Quick-Paste 等第三方内核作底层；可借鉴其交互细节。
3. 新增需求先判 P0/P1/P2，不随意扩范围；P2 一律不进首期。
4. 每里程碑输出测试报告：已完成项、待验证项、阻塞问题；判据带鉴别力证明。
5. 事实以盘上证据为准：引用 Fluxing 行为时给文件路径；未验证的写「推断」，不冒充已核实。
6. 资源预算（§8）是闸门，超标即阻塞，不静默放宽。
7. 破坏性测试用自造夹具；不碰用户真实短语数据。
8. 牢记定位：FluxPhrase 是系统级独立短语宿主，与 Fluxing 格式互通，不是输入法、不是文本扩展器。

追加硬约束（spec §5 / §10）：

- `phrase-core` **禁止依赖 IPC/输入法引擎/rime_api**；单测工程独立编译通过即 R9 闸门（§9-R9）。
- **判据必须有鉴别力**：好/坏样本各跑一次，坏样本必须判红；0 命中不等于生效（§10.2）。Task 7 含变异测试证明。
- 破坏性验收一律用自造夹具，不碰用户真实数据与 rime_claude 仓库（§10.10）。真实 phrases.yaml 只允许**只读复制副本**进夹具目录（Task 9），且副本不入库（.gitignore）。
- 兼容 = **含 quirk 的逐行为一致**。Fluxing codec 移植只改名字/类型名，函数体逐字保留；不得「顺手修 bug」。
- 工具链缺失（vswhere 查不到 VS C++ x64 工具集）= 阻塞，报告并请用户批准安装；**不自动安装任何系统软件**。
- 所有命令在仓库根 `F:\soft\00selfmade\fluxphrase` 下用 PowerShell 7 执行；构建/测试统一走 `tools\build-and-test.ps1`，退出码必须为 0。
- 每任务结束独立 git 提交；提交身份只用仓库本地配置，不改用户全局 git config。

---

## File Structure

```
F:\soft\00selfmade\fluxphrase\
  flux-phrase.sln                          # 解决方案（Debug|x64 + Release|x64，仅 x64）
  .gitignore                               # build/ .vs/ *.user *.aps 临时夹具 真实样本副本
  tools\build-and-test.ps1                 # vswhere 发现 MSBuild → 构建 → 跑测试，退出码传递
  src\phrase-core\
    phrase-core.vcxproj                    # 静态库工程；ClCompile 通配符含 yaml-cpp 29 个 cpp
    include\phrasecore\
      Utf8.h                               # Win32 UTF-8 ↔ UTF-16 转换（header-only）
      Version.h                            # PhraseCoreVersion() 声明（库锚点）
      FluxingCodec.h                       # FluxingPhrase + LoadFluxingYaml/SaveFluxingYaml
      Model.h                              # Category/Phrase/Library + CRUD + Save/LoadLibrary + BackupCorruptFile
      Search.h                             # SearchPhrases
      Converter.h                          # ImportReport + ImportFluxing/ExportFluxing
    src\
      PhraseCore.cpp                       # 版本锚点 TU（保证静态库非空）
      FluxingCodec.cpp                     # 逐字移植的 Fluxing YAML I/O
      Model.cpp                            # 富模型 CRUD + yaml-cpp 持久化 + 损坏备份
      Search.cpp                           # 大小写不敏感子串搜索 + 排序
      Converter.cpp                        # 双向转换器
  test\
    phrase-core-tests.vcxproj              # 控制台测试工程（wmain），ProjectReference → phrase-core
    harness.h                              # TEST_CASE 注册 + CHECK/CHECK_EQ（自制最小 harness）
    main.cpp                               # wmain；argv[1]=夹具根；逐测试跑，失败返回 1
    testutil.h                             # 夹具路径/存在性/字节读写助手
    test_smoke.cpp                         # Task 1 冒烟
    test_fluxing_codec.cpp                 # Task 2 兼容 codec 表征测试（含 quirk）
    test_model.cpp                         # Task 4 CRUD/往返/损坏负对照
    test_search.cpp                        # Task 5 搜索语义 + 5000 条性能闸门
    test_converter.cpp                     # Task 6 导入导出 + 样本夹具
    test_tolerance_gate.cpp                # Task 7 超集容忍度闸门 G1–G8 + 判定输出
    fixtures\
      sample-phrases.yaml                  # 自造样本（BOM+CRLF，4 条/2 分类），入库
      real-phrases-sample.yaml             # Task 9 只读复制的真实样本副本，不入库（可能不存在）
      _tmp_*                               # 测试运行时自造临时夹具，不入库，用后即删
  thirdparty\yaml-cpp\                     # robocopy 自 rime_claude\librime\deps\yaml-cpp（include+src）
  docs\
    fluxphrase-development-plan-v2.md               # 已存在（spec）
    FluxPhrase-Development-Plan.md                  # 已存在（原稿，不动）
    phrases-yaml-format-guide.md                # Task 3 产出
    storage-design-decision.md                         # Task 7 产出
    extraction-boundary-audit.md                         # Task 8 产出
    reports\M0-report.md                   # Task 7 初版 / Task 9 终版
```

职责边界：`FluxingCodec` 只负责与 Fluxing 文件的行为级兼容（含 quirk）；`Model` 只负责富模型与自用持久化；`Converter` 是两者之间唯一的映射通道；`Search` 只读 Library。任何文件不得 include IPC/rime/WeaselServer 头文件。

---

### Task 1: 工程骨架 + 工具链 + 测试 harness（独立编译闸门）

**Files:**
- Create: `F:\soft\00selfmade\fluxphrase\.gitignore`
- Create: `F:\soft\00selfmade\fluxphrase\tools\build-and-test.ps1`
- Create: `F:\soft\00selfmade\fluxphrase\flux-phrase.sln`
- Create: `F:\soft\00selfmade\fluxphrase\src\phrase-core\phrase-core.vcxproj`
- Create: `F:\soft\00selfmade\fluxphrase\test\phrase-core-tests.vcxproj`
- Create: `F:\soft\00selfmade\fluxphrase\src\phrase-core\include\phrasecore\Utf8.h`
- Create: `F:\soft\00selfmade\fluxphrase\src\phrase-core\include\phrasecore\Version.h`
- Create: `F:\soft\00selfmade\fluxphrase\src\phrase-core\src\PhraseCore.cpp`
- Create: `F:\soft\00selfmade\fluxphrase\test\harness.h`
- Create: `F:\soft\00selfmade\fluxphrase\test\main.cpp`
- Create: `F:\soft\00selfmade\fluxphrase\test\testutil.h`
- Create: `F:\soft\00selfmade\fluxphrase\test\test_smoke.cpp`
- Copy（只读源）: `F:\soft\00selfmade\rime_claude\librime\deps\yaml-cpp\{include,src}` → `F:\soft\00selfmade\fluxphrase\thirdparty\yaml-cpp\{include,src}`

**Interfaces:**
- Consumes: 无（首任务）。
- Produces:
  - `phrasecore::Utf8ToWide(const std::string&) -> std::wstring`、`phrasecore::WideToUtf8(const std::wstring&) -> std::string`（Utf8.h，inline）
  - `phrasecore::PhraseCoreVersion() -> const char*`（Version.h）
  - harness 宏 `TEST_CASE(name)`、`CHECK(expr)`、`CHECK_EQ(a,b)`；全局 `extern std::wstring g_fixtureRoot`
  - `testutil::FixturePath(const std::wstring& name) -> std::wstring`、`FileExists(const std::wstring&) -> bool`、`ReadFileBytes(const std::wstring&) -> std::string`、`WriteFileBytes(const std::wstring&, const std::string&) -> bool`
  - 构建/测试入口：`pwsh -NoProfile -File tools\build-and-test.ps1`（退出码 0 = 构建成功且全部测试通过）

- [ ] **Step 1: 检测工具链（缺失即阻塞，不自动安装）**

```powershell
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
if (-not (Test-Path $vswhere)) { Write-Host 'BLOCKED: vswhere 不存在'; exit 2 }
$vsPath = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vsPath) { Write-Host 'BLOCKED: 未找到带 C++ x64 工具集的 Visual Studio'; exit 2 }
Write-Host "VS: $vsPath"
Test-Path (Join-Path $vsPath 'MSBuild\Current\Bin\MSBuild.exe')
```

Expected: 打印 VS 安装路径且最后一行 `True`。若 BLOCKED：停止执行，向用户报告缺失项并请求批准安装（winget/VS Installer），获批前不得继续。
条件回退：若安装的是 VS2019（v142）而非 VS2022，把下面两个 vcxproj 中 `<PlatformToolset>v143</PlatformToolset>` 全部改为 `v142`，其余不变。

- [ ] **Step 2: git 初始化 + 首提交现有文档**

```powershell
git init
if (-not (git config user.name)) { git config user.name 'fluxphrase'; git config user.email 'fluxphrase@local' }
git add docs
git commit -m "chore: init fluxphrase repo with approved design docs"
```

Expected: 提交成功（docs 下已有 v2 与原稿）。身份只写仓库本地配置。

- [ ] **Step 3: 写 .gitignore**

```gitignore
build/
.vs/
*.user
*.aps
test/fixtures/_tmp_*
test/fixtures/real-phrases-sample.yaml
```

- [ ] **Step 4: vendored yaml-cpp（只读复制，robocopy 退出码 ≤7 为成功）**

```powershell
robocopy "F:\soft\00selfmade\rime_claude\librime\deps\yaml-cpp\include" "F:\soft\00selfmade\fluxphrase\thirdparty\yaml-cpp\include" /E /NFL /NDL /NJH /NJS
if ($LASTEXITCODE -gt 7) { throw "robocopy include failed: $LASTEXITCODE" }
robocopy "F:\soft\00selfmade\rime_claude\librime\deps\yaml-cpp\src" "F:\soft\00selfmade\fluxphrase\thirdparty\yaml-cpp\src" /E /NFL /NDL /NJH /NJS
if ($LASTEXITCODE -gt 7) { throw "robocopy src failed: $LASTEXITCODE" }
(Get-ChildItem "F:\soft\00selfmade\fluxphrase\thirdparty\yaml-cpp\src\*.cpp").Count
```

Expected: 最后一行 `29`。源仓库全程只读。

- [ ] **Step 5: 写 harness / main / testutil / Utf8 / Version / 锚点 / 冒烟测试 / 驱动脚本**

`test\harness.h`：

```cpp
#pragma once
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

namespace harness {

struct TestCase {
  std::string name;
  std::function<void()> fn;
};

inline std::vector<TestCase>& Registry() {
  static std::vector<TestCase> reg;
  return reg;
}

inline int& FailureCount() {
  static int count = 0;
  return count;
}

struct Registrar {
  Registrar(const char* name, std::function<void()> fn) {
    Registry().push_back({name, std::move(fn)});
  }
};

inline void ReportFailure(const char* file, int line, const char* expr) {
  ++FailureCount();
  std::printf("  FAIL %s:%d: %s\n", file, line, expr);
}

}  // namespace harness

#define TEST_CASE(name)                                        \
  static void name();                                          \
  static ::harness::Registrar reg_##name(#name, name);         \
  static void name()

#define CHECK(expr)                                            \
  do {                                                         \
    if (!(expr)) ::harness::ReportFailure(__FILE__, __LINE__, #expr); \
  } while (0)

#define CHECK_EQ(a, b)                                         \
  do {                                                         \
    if (!((a) == (b)))                                         \
      ::harness::ReportFailure(__FILE__, __LINE__, #a " == " #b); \
  } while (0)
```

`test\main.cpp`：

```cpp
#include "harness.h"
#include <cstdio>
#include <string>

// argv[1] = 夹具根目录（宽字符）。默认相对仓库根的 test\fixtures。
std::wstring g_fixtureRoot = L"test\\fixtures";

int wmain(int argc, wchar_t* argv[]) {
  if (argc > 1) g_fixtureRoot = argv[1];
  int failed = 0;
  for (auto& tc : harness::Registry()) {
    harness::FailureCount() = 0;
    std::printf("[RUN ] %s\n", tc.name.c_str());
    tc.fn();
    if (harness::FailureCount() > 0) {
      ++failed;
      std::printf("[FAIL] %s (%d checks)\n", tc.name.c_str(), harness::FailureCount());
    } else {
      std::printf("[ OK ] %s\n", tc.name.c_str());
    }
  }
  std::printf("== %zu tests, %d failed ==\n", harness::Registry().size(), failed);
  return failed == 0 ? 0 : 1;
}
```

`test\testutil.h`：

```cpp
#pragma once
#include <windows.h>
#include <fstream>
#include <iterator>
#include <string>

extern std::wstring g_fixtureRoot;

namespace testutil {

inline std::wstring FixturePath(const std::wstring& name) {
  return g_fixtureRoot + L"\\" + name;
}

inline bool FileExists(const std::wstring& path) {
  DWORD attr = GetFileAttributesW(path.c_str());
  return attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_DIRECTORY);
}

inline std::string ReadFileBytes(const std::wstring& path) {
  std::ifstream f(path, std::ios::binary);
  if (!f) return std::string();
  return std::string((std::istreambuf_iterator<char>(f)),
                     std::istreambuf_iterator<char>());
}

inline bool WriteFileBytes(const std::wstring& path, const std::string& bytes) {
  std::ofstream f(path, std::ios::binary | std::ios::trunc);
  if (!f) return false;
  f.write(bytes.data(), (std::streamsize)bytes.size());
  return f.good();
}

}  // namespace testutil
```

`src\phrase-core\include\phrasecore\Utf8.h`：

```cpp
#pragma once
#include <windows.h>
#include <string>

namespace phrasecore {

inline std::wstring Utf8ToWide(const std::string& utf8) {
  if (utf8.empty()) return std::wstring();
  int n = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), (int)utf8.size(), nullptr, 0);
  std::wstring out(n, L'\0');
  MultiByteToWideChar(CP_UTF8, 0, utf8.data(), (int)utf8.size(), out.data(), n);
  return out;
}

inline std::string WideToUtf8(const std::wstring& wide) {
  if (wide.empty()) return std::string();
  int n = WideCharToMultiByte(CP_UTF8, 0, wide.data(), (int)wide.size(),
                              nullptr, 0, nullptr, nullptr);
  std::string out(n, '\0');
  WideCharToMultiByte(CP_UTF8, 0, wide.data(), (int)wide.size(),
                      out.data(), n, nullptr, nullptr);
  return out;
}

}  // namespace phrasecore
```

`src\phrase-core\include\phrasecore\Version.h`：

```cpp
#pragma once

namespace phrasecore {
// 静态库锚点：保证 phrase-core.lib 至少有一个 TU；后续任务加入真实代码。
const char* PhraseCoreVersion();
}  // namespace phrasecore
```

`src\phrase-core\src\PhraseCore.cpp`：

```cpp
#include "phrasecore/Version.h"

namespace phrasecore {
const char* PhraseCoreVersion() { return "0.1.0-m0"; }
}  // namespace phrasecore
```

`test\test_smoke.cpp`：

```cpp
#include "harness.h"
#include "testutil.h"
#include "phrasecore/Utf8.h"
#include "phrasecore/Version.h"
#include <string>

TEST_CASE(smoke_utf8_roundtrip) {
  std::wstring original = L"你好，FluxPhrase！αβγ";
  std::string utf8 = phrasecore::WideToUtf8(original);
  std::wstring back = phrasecore::Utf8ToWide(utf8);
  CHECK_EQ(back, original);
  CHECK(utf8.size() > original.size());  // 非 ASCII 在 UTF-8 中变长
}

TEST_CASE(smoke_version_anchor) {
  CHECK_EQ(std::string(phrasecore::PhraseCoreVersion()), std::string("0.1.0-m0"));
}

TEST_CASE(smoke_fixture_root) {
  CHECK(!g_fixtureRoot.empty());
}
```

`tools\build-and-test.ps1`：

```powershell
# 构建 Release|x64 并运行 phrase-core 测试。退出码 0 = 全绿。
param([string]$Configuration = 'Release')
$ErrorActionPreference = 'Stop'
$repoRoot = Split-Path -Parent $PSScriptRoot
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
if (-not (Test-Path $vswhere)) { Write-Host 'BLOCKED: vswhere not found'; exit 2 }
$vsPath = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vsPath) { Write-Host 'BLOCKED: no VS with C++ x64 tools'; exit 2 }
$msbuild = Join-Path $vsPath 'MSBuild\Current\Bin\MSBuild.exe'
if (-not (Test-Path $msbuild)) { Write-Host "BLOCKED: MSBuild not found at $msbuild"; exit 2 }
& $msbuild (Join-Path $repoRoot 'flux-phrase.sln') /p:Configuration=$Configuration /p:Platform=x64 /m /nologo /v:m
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
$exe = Join-Path $repoRoot "build\$Configuration\phrase-core-tests.exe"
& $exe (Join-Path $repoRoot 'test\fixtures')
exit $LASTEXITCODE
```

- [ ] **Step 6: 跑构建验证红（此时尚无 sln/工程文件）**

Run: `pwsh -NoProfile -File tools\build-and-test.ps1`
Expected: 非零退出码；MSBuild 报找不到 `flux-phrase.sln`（MSB1009 或同类）。这是骨架任务的 bootstrap 红。

- [ ] **Step 7: 写解决方案与两个工程文件**

`flux-phrase.sln`（缩进为 Tab）：

```text
Microsoft Visual Studio Solution File, Format Version 12.00
# Visual Studio Version 17
VisualStudioVersion = 17.0.31903.59
MinimumVisualStudioVersion = 10.0.40219.1
Project("{8BC9CEB8-8B4A-11D0-8D11-00A0C91BC942}") = "phrase-core", "src\phrase-core\phrase-core.vcxproj", "{6A1B2C3D-0001-4A0A-9E01-000000000001}"
EndProject
Project("{8BC9CEB8-8B4A-11D0-8D11-00A0C91BC942}") = "phrase-core-tests", "test\phrase-core-tests.vcxproj", "{6A1B2C3D-0002-4A0A-9E02-000000000002}"
EndProject
Global
	GlobalSection(SolutionConfigurationPlatforms) = preSolution
		Debug|x64 = Debug|x64
		Release|x64 = Release|x64
	EndGlobalSection
	GlobalSection(ProjectConfigurationPlatforms) = postSolution
		{6A1B2C3D-0001-4A0A-9E01-000000000001}.Debug|x64.ActiveCfg = Debug|x64
		{6A1B2C3D-0001-4A0A-9E01-000000000001}.Debug|x64.Build.0 = Debug|x64
		{6A1B2C3D-0001-4A0A-9E01-000000000001}.Release|x64.ActiveCfg = Release|x64
		{6A1B2C3D-0001-4A0A-9E01-000000000001}.Release|x64.Build.0 = Release|x64
		{6A1B2C3D-0002-4A0A-9E02-000000000002}.Debug|x64.ActiveCfg = Debug|x64
		{6A1B2C3D-0002-4A0A-9E02-000000000002}.Debug|x64.Build.0 = Debug|x64
		{6A1B2C3D-0002-4A0A-9E02-000000000002}.Release|x64.ActiveCfg = Release|x64
		{6A1B2C3D-0002-4A0A-9E02-000000000002}.Release|x64.Build.0 = Release|x64
	EndGlobalSection
	GlobalSection(SolutionProperties) = preSolution
		HideSolutionNode = FALSE
	EndGlobalSection
	GlobalSection(ExtensibilityGlobals) = postSolution
		SolutionGuid = {6A1B2C3D-0000-4A0A-9E00-000000000000}
	EndGlobalSection
EndGlobal
```

`src\phrase-core\phrase-core.vcxproj`：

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
    <ProjectGuid>{6A1B2C3D-0001-4A0A-9E01-000000000001}</ProjectGuid>
    <RootNamespace>phrasecore</RootNamespace>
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
      <AdditionalIncludeDirectories>$(ProjectDir)include;$(SolutionDir)thirdparty\yaml-cpp\include;%(AdditionalIncludeDirectories)</AdditionalIncludeDirectories>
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
      <AdditionalIncludeDirectories>$(ProjectDir)include;$(SolutionDir)thirdparty\yaml-cpp\include;%(AdditionalIncludeDirectories)</AdditionalIncludeDirectories>
    </ClCompile>
  </ItemDefinitionGroup>
  <ItemGroup>
    <ClCompile Include="src\*.cpp" />
    <ClCompile Include="..\..\thirdparty\yaml-cpp\src\*.cpp" />
  </ItemGroup>
  <ItemGroup>
    <ClInclude Include="include\phrasecore\*.h" />
  </ItemGroup>
  <Import Project="$(VCTargetsPath)\Microsoft.Cpp.targets" />
</Project>
```

`test\phrase-core-tests.vcxproj`：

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
    <ProjectGuid>{6A1B2C3D-0002-4A0A-9E02-000000000002}</ProjectGuid>
    <RootNamespace>phrasecoretests</RootNamespace>
    <WindowsTargetPlatformVersion>10.0</WindowsTargetPlatformVersion>
  </PropertyGroup>
  <Import Project="$(VCTargetsPath)\Microsoft.Cpp.Default.props" />
  <PropertyGroup Condition="'$(Configuration)|$(Platform)'=='Debug|x64'" Label="Configuration">
    <ConfigurationType>Application</ConfigurationType>
    <UseDebugLibraries>true</UseDebugLibraries>
    <PlatformToolset>v143</PlatformToolset>
    <CharacterSet>Unicode</CharacterSet>
  </PropertyGroup>
  <PropertyGroup Condition="'$(Configuration)|$(Platform)'=='Release|x64'" Label="Configuration">
    <ConfigurationType>Application</ConfigurationType>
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
      <PreprocessorDefinitions>WIN32_LEAN_AND_MEAN;NOMINMAX;_CRT_SECURE_NO_WARNINGS;_DEBUG;%(PreprocessorDefinitions)</PreprocessorDefinitions>
      <AdditionalIncludeDirectories>$(ProjectDir);$(SolutionDir)src\phrase-core\include;%(AdditionalIncludeDirectories)</AdditionalIncludeDirectories>
    </ClCompile>
    <Link>
      <SubSystem>Console</SubSystem>
      <EntryPointName>wmainCRTStartup</EntryPointName>
    </Link>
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
      <PreprocessorDefinitions>WIN32_LEAN_AND_MEAN;NOMINMAX;_CRT_SECURE_NO_WARNINGS;NDEBUG;%(PreprocessorDefinitions)</PreprocessorDefinitions>
      <AdditionalIncludeDirectories>$(ProjectDir);$(SolutionDir)src\phrase-core\include;%(AdditionalIncludeDirectories)</AdditionalIncludeDirectories>
    </ClCompile>
    <Link>
      <SubSystem>Console</SubSystem>
      <EntryPointName>wmainCRTStartup</EntryPointName>
      <EnableCOMDATFolding>true</EnableCOMDATFolding>
      <OptimizeReferences>true</OptimizeReferences>
    </Link>
  </ItemDefinitionGroup>
  <ItemGroup>
    <ClCompile Include="*.cpp" />
  </ItemGroup>
  <ItemGroup>
    <ClInclude Include="harness.h" />
    <ClInclude Include="testutil.h" />
  </ItemGroup>
  <ItemGroup>
    <ProjectReference Include="..\src\phrase-core\phrase-core.vcxproj">
      <Project>{6a1b2c3d-0001-4a0a-9e01-000000000001}</Project>
    </ProjectReference>
  </ItemGroup>
  <Import Project="$(VCTargetsPath)\Microsoft.Cpp.targets" />
</Project>
```

说明：ClCompile 用通配符，MSBuild 在求值期展开——后续任务新增 `src\*.cpp` / `test\*.cpp` 无需改工程文件。yaml-cpp 的 29 个 cpp 直接编进 phrase-core.lib（YAML_CPP_STATIC_DEFINE 保证静态符号）。/MT(d) 满足零第三方运行时约束。

- [ ] **Step 8: 跑构建+测试验证绿**

Run: `pwsh -NoProfile -File tools\build-and-test.ps1`
Expected: 退出码 0；输出含 `[ OK ] smoke_utf8_roundtrip`、`[ OK ] smoke_version_anchor`、`[ OK ] smoke_fixture_root`，末行 `== 3 tests, 0 failed ==`。phrase-core 独立编译通过 = R9 闸门首次达成。

- [ ] **Step 9: 提交**

```powershell
git add .gitignore tools flux-phrase.sln src test thirdparty
git commit -m "feat(m0): project skeleton, vendored yaml-cpp, minimal test harness (3 smoke tests green)"
```

---

### Task 2: Fluxing 兼容 codec 逐字提取

**Files:**
- Create: `F:\soft\00selfmade\fluxphrase\src\phrase-core\include\phrasecore\FluxingCodec.h`
- Create: `F:\soft\00selfmade\fluxphrase\src\phrase-core\src\FluxingCodec.cpp`
- Test: `F:\soft\00selfmade\fluxphrase\test\test_fluxing_codec.cpp`
- 只读参照: `F:\soft\00selfmade\rime_claude\WeaselServer\PhrasesDialogIPC.cpp:361-486`、`F:\soft\00selfmade\rime_claude\include\FluxingPipeProtocol.h:61-64`

**Interfaces:**
- Consumes: `phrasecore::WideToUtf8/Utf8ToWide`（Task 1）；harness/testutil（Task 1）。
- Produces:
  - `struct phrasecore::FluxingPhrase { std::wstring text; std::wstring category; };`（镜像 fluxing::PipePhrase；category 空 = 无分类）
  - `bool phrasecore::LoadFluxingYaml(const std::wstring& path, std::vector<FluxingPhrase>& out);`
  - `bool phrasecore::SaveFluxingYaml(const std::wstring& path, const std::vector<FluxingPhrase>& phrases);`

兼容定义：**含 quirk 的逐行为一致**。函数体从 PhrasesDialogIPC.cpp 逐字搬运，仅做三处机械替换：`PhrasesDialogIPC::LoadPhrasesFromYaml`→`LoadFluxingYaml`、`PhrasesDialogIPC::SavePhrasesToYaml`→`SaveFluxingYaml`、`PipePhrase`→`FluxingPhrase`；匿名 namespace 助手 YamlTrim/YamlUnquote 原样保留。禁止修改任何逻辑（包括未知行兜底覆盖、inPhrase 不重置等 quirk——它们是兼容对象，不是待修 bug）。

- [ ] **Step 1: 写失败测试（表征测试，锁定 Fluxing 行为含 quirk）**

`test\test_fluxing_codec.cpp`：

```cpp
#include "harness.h"
#include "testutil.h"
#include "phrasecore/FluxingCodec.h"
#include "phrasecore/Utf8.h"
#include <string>
#include <vector>

static std::wstring WriteTemp(const std::wstring& name, const std::string& bytes) {
  std::wstring path = testutil::FixturePath(name);
  CHECK(testutil::WriteFileBytes(path, bytes));
  return path;
}

static void RemoveTemp(const std::wstring& path) { DeleteFileW(path.c_str()); }

// Fluxing 保存格式：BOM + 每行 CRLF。
static std::string FluxingBytes(const std::vector<std::wstring>& lines) {
  std::string s = "\xEF\xBB\xBF";
  for (const auto& l : lines) {
    s += phrasecore::WideToUtf8(l);
    s += "\r\n";
  }
  return s;
}

TEST_CASE(codec_roundtrip_bytes_exact) {
  std::vector<phrasecore::FluxingPhrase> src = {
      {L"你好", L"问候"}, {L"谢谢", L""}};
  std::wstring path = testutil::FixturePath(L"_tmp_codec_rt.yaml");
  CHECK(phrasecore::SaveFluxingYaml(path, src));
  std::string expected = FluxingBytes({
      L"- category: \"问候\"", L"  text: \"你好\"", L"- text: \"谢谢\""});
  CHECK_EQ(testutil::ReadFileBytes(path), expected);  // 字节级：BOM+CRLF+引号形式
  std::vector<phrasecore::FluxingPhrase> back;
  CHECK(phrasecore::LoadFluxingYaml(path, back));
  CHECK_EQ(back.size(), (size_t)2);
  CHECK_EQ(back[0].text, L"你好");
  CHECK_EQ(back[0].category, L"问候");
  CHECK_EQ(back[1].text, L"谢谢");
  CHECK(back[1].category.empty());
  RemoveTemp(path);
}

TEST_CASE(codec_quirk_unknown_field_overwrites_text) {
  // PhrasesDialogIPC.cpp:443-446 兜底：未知行整行覆盖 cur.text
  std::wstring path = WriteTemp(L"_tmp_codec_g2.yaml",
      FluxingBytes({L"- text: \"你好\"", L"  id: 5"}));
  std::vector<phrasecore::FluxingPhrase> out;
  CHECK(phrasecore::LoadFluxingYaml(path, out));
  CHECK_EQ(out.size(), (size_t)1);
  CHECK_EQ(out[0].text, L"id: 5");  // 污染是 Fluxing 的真实行为，必须保留
  RemoveTemp(path);
}

TEST_CASE(codec_comment_and_blank_skipped) {
  std::wstring path = WriteTemp(L"_tmp_codec_cmt.yaml",
      FluxingBytes({L"- text: \"你好\"", L"  # note", L"", L"- text: \"再见\""}));
  std::vector<phrasecore::FluxingPhrase> out;
  CHECK(phrasecore::LoadFluxingYaml(path, out));
  CHECK_EQ(out.size(), (size_t)2);
  CHECK_EQ(out[0].text, L"你好");
  CHECK_EQ(out[1].text, L"再见");
  RemoveTemp(path);
}

TEST_CASE(codec_empty_file_returns_true) {
  std::wstring path = WriteTemp(L"_tmp_codec_empty.yaml", "");
  std::vector<phrasecore::FluxingPhrase> out;
  CHECK(phrasecore::LoadFluxingYaml(path, out));
  CHECK(out.empty());
  RemoveTemp(path);
}

TEST_CASE(codec_garbage_without_dash_returns_true_empty) {
  std::wstring path = WriteTemp(L"_tmp_codec_garbage.yaml",
      FluxingBytes({L"garbage"}));
  std::vector<phrasecore::FluxingPhrase> out;
  CHECK(phrasecore::LoadFluxingYaml(path, out));  // 无 "- " 行 ⇒ inPhrase 恒 false
  CHECK(out.empty());
  RemoveTemp(path);
}

TEST_CASE(codec_missing_file_returns_false) {
  std::vector<phrasecore::FluxingPhrase> out;
  CHECK(!phrasecore::LoadFluxingYaml(
      testutil::FixturePath(L"_tmp_codec_nonexistent.yaml"), out));
}

TEST_CASE(codec_save_missing_dir_returns_false) {
  std::vector<phrasecore::FluxingPhrase> src = {{L"你好", L""}};
  CHECK(!phrasecore::SaveFluxingYaml(
      testutil::FixturePath(L"_no_such_dir_\\x.yaml"), src));
}

TEST_CASE(codec_embedded_quotes_roundtrip) {
  // YamlUnquote 只剥一对外层引号，无转义处理 ⇒ 内嵌引号可稳定往返
  std::vector<phrasecore::FluxingPhrase> src = {{L"他说\"你好\"", L""}};
  std::wstring path = testutil::FixturePath(L"_tmp_codec_q.yaml");
  CHECK(phrasecore::SaveFluxingYaml(path, src));
  std::vector<phrasecore::FluxingPhrase> back;
  CHECK(phrasecore::LoadFluxingYaml(path, back));
  CHECK_EQ(back.size(), (size_t)1);
  CHECK_EQ(back[0].text, L"他说\"你好\"");
  RemoveTemp(path);
}

TEST_CASE(codec_single_quote_form) {
  std::wstring path = WriteTemp(L"_tmp_codec_sq.yaml",
      FluxingBytes({L"- text: '你好'"}));
  std::vector<phrasecore::FluxingPhrase> out;
  CHECK(phrasecore::LoadFluxingYaml(path, out));
  CHECK_EQ(out.size(), (size_t)1);
  CHECK_EQ(out[0].text, L"你好");
  RemoveTemp(path);
}

TEST_CASE(codec_save_skips_both_empty) {
  std::vector<phrasecore::FluxingPhrase> src = {{L"", L""}, {L"有效", L""}};
  std::wstring path = testutil::FixturePath(L"_tmp_codec_skip.yaml");
  CHECK(phrasecore::SaveFluxingYaml(path, src));
  CHECK_EQ(testutil::ReadFileBytes(path), FluxingBytes({L"- text: \"有效\""}));
  RemoveTemp(path);
}

TEST_CASE(codec_quoted_whitespace_preserved) {
  std::wstring path = WriteTemp(L"_tmp_codec_ws.yaml",
      FluxingBytes({L"- text: \" 你好 \""}));
  std::vector<phrasecore::FluxingPhrase> out;
  CHECK(phrasecore::LoadFluxingYaml(path, out));
  CHECK_EQ(out.size(), (size_t)1);
  CHECK_EQ(out[0].text, L" 你好 ");  // 引号内首尾空白保留
  RemoveTemp(path);
}
```

- [ ] **Step 2: 跑测试验证红**

Run: `pwsh -NoProfile -File tools\build-and-test.ps1`
Expected: 编译失败——`phrasecore/FluxingCodec.h` 不存在（C1083）。这是本任务的红。

- [ ] **Step 3: 写头文件 + 逐字移植实现**

`src\phrase-core\include\phrasecore\FluxingCodec.h`：

```cpp
#pragma once
#include <string>
#include <vector>

namespace phrasecore {

// 镜像 fluxing::PipePhrase（rime_claude include\FluxingPipeProtocol.h:61-64）。
struct FluxingPhrase {
  std::wstring text;
  std::wstring category;  // 空 = 无分类
};

// 逐字移植 Fluxing LoadPhrasesFromYaml（PhrasesDialogIPC.cpp:383-452）。
// 兼容 = 含 quirk 的逐行为一致；不得修改逻辑。
bool LoadFluxingYaml(const std::wstring& path, std::vector<FluxingPhrase>& out);

// 逐字移植 Fluxing SavePhrasesToYaml（PhrasesDialogIPC.cpp:454-486）。
bool SaveFluxingYaml(const std::wstring& path, const std::vector<FluxingPhrase>& phrases);

}  // namespace phrasecore
```

`src\phrase-core\src\FluxingCodec.cpp`（函数体逐字来自 PhrasesDialogIPC.cpp:361-486，仅名字/类型名替换）：

```cpp
#include "phrasecore/FluxingCodec.h"
#include <windows.h>
#include <fstream>
#include <iterator>

namespace phrasecore {

namespace {

std::wstring YamlTrim(const std::wstring& s) {
  size_t a = 0, b = s.size();
  while (a < b && (s[a] == L' ' || s[a] == L'\t' || s[a] == L'\r'))
    ++a;
  while (b > a && (s[b - 1] == L' ' || s[b - 1] == L'\t' || s[b - 1] == L'\r'))
    --b;
  return s.substr(a, b - a);
}

std::wstring YamlUnquote(const std::wstring& s) {
  std::wstring t = YamlTrim(s);
  if (t.size() >= 2 && t.front() == L'"' && t.back() == L'"') {
    return t.substr(1, t.size() - 2);
  }
  if (t.size() >= 2 && t.front() == L'\'' && t.back() == L'\'') {
    return t.substr(1, t.size() - 2);
  }
  return t;
}

}  // namespace

bool LoadFluxingYaml(const std::wstring& path,
                     std::vector<FluxingPhrase>& out) {
  std::ifstream f(path, std::ios::binary);
  if (!f) return false;

  std::string content((std::istreambuf_iterator<char>(f)),
                       std::istreambuf_iterator<char>());
  if (content.size() >= 3 && (unsigned char)content[0] == 0xEF &&
      (unsigned char)content[1] == 0xBB && (unsigned char)content[2] == 0xBF) {
    content = content.substr(3);
  }

  std::wstring wtext;
  if (!content.empty()) {
    int wlen = MultiByteToWideChar(CP_UTF8, 0, content.c_str(),
                                    (int)content.size(), nullptr, 0);
    if (wlen > 0) {
      wtext.resize(wlen);
      MultiByteToWideChar(CP_UTF8, 0, content.c_str(),
                          (int)content.size(), &wtext[0], wlen);
    }
  }

  out.clear();
  size_t pos = 0;
  FluxingPhrase cur;
  bool inPhrase = false;
  while (pos <= wtext.size()) {
    size_t eol = wtext.find(L'\n', pos);
    if (eol == std::wstring::npos) eol = wtext.size();
    std::wstring line = wtext.substr(pos, eol - pos);
    if (!line.empty() && line.back() == L'\r') line.pop_back();
    pos = eol + 1;

    auto trimmed = YamlTrim(line);
    if (trimmed.empty() || trimmed[0] == L'#') continue;

    if (trimmed.size() >= 2 && trimmed[0] == L'-' &&
        (trimmed[1] == L' ' || trimmed[1] == L'\t')) {
      if (inPhrase) out.push_back(cur);
      cur = FluxingPhrase();
      inPhrase = true;

      auto rest = trimmed.substr(2);
      auto trimmedRest = YamlTrim(rest);
      if (trimmedRest.size() >= 9 &&
          trimmedRest.substr(0, 9) == L"category:") {
        cur.category = YamlUnquote(trimmedRest.substr(9));
      } else if (trimmedRest.size() >= 5 &&
                 trimmedRest.substr(0, 5) == L"text:") {
        cur.text = YamlUnquote(trimmedRest.substr(5));
      }
    } else if (inPhrase) {
      auto trimmedFull = YamlTrim(line);
      if (trimmedFull.size() >= 9 &&
          trimmedFull.substr(0, 9) == L"category:") {
        cur.category = YamlUnquote(trimmedFull.substr(9));
      } else if (trimmedFull.size() >= 5 &&
                 trimmedFull.substr(0, 5) == L"text:") {
        cur.text = YamlUnquote(trimmedFull.substr(5));
      } else if (!trimmedFull.empty() && trimmedFull[0] != L'-' &&
                 trimmedFull[0] != L'#') {
        cur.text = trimmedFull;
      }
    }
    if (pos > wtext.size()) break;
  }
  if (inPhrase) out.push_back(cur);
  return true;
}

bool SaveFluxingYaml(const std::wstring& path,
                     const std::vector<FluxingPhrase>& data) {
  std::string utf8;
  utf8 += "\xEF\xBB\xBF";  // UTF-8 BOM

  auto appendLine = [&utf8](const std::wstring& wline) {
    int len = WideCharToMultiByte(CP_UTF8, 0, wline.c_str(),
                                  (int)wline.size(), nullptr, 0,
                                  nullptr, nullptr);
    if (len > 0) {
      std::string buf(len, 0);
      WideCharToMultiByte(CP_UTF8, 0, wline.c_str(),
                          (int)wline.size(), &buf[0], len, nullptr, nullptr);
      utf8 += buf;
    }
    utf8 += "\r\n";
  };

  for (const auto& p : data) {
    if (!p.category.empty()) {
      appendLine(L"- category: \"" + p.category + L"\"");
      appendLine(L"  text: \"" + p.text + L"\"");
    } else if (!p.text.empty()) {
      appendLine(L"- text: \"" + p.text + L"\"");
    }
  }

  std::ofstream f(path, std::ios::binary | std::ios::trunc);
  if (!f) return false;
  f.write(utf8.c_str(), utf8.size());
  f.close();
  return f.good();
}

}  // namespace phrasecore
```

- [ ] **Step 4: 跑测试验证绿**

Run: `pwsh -NoProfile -File tools\build-and-test.ps1`
Expected: 退出码 0；末行 `== 14 tests, 0 failed ==`（3 冒烟 + 11 codec）。

- [ ] **Step 5: 提交**

```powershell
git add src/phrase-core/include/phrasecore/FluxingCodec.h src/phrase-core/src/FluxingCodec.cpp test/test_fluxing_codec.cpp
git commit -m "feat(m0): verbatim Fluxing YAML codec port with characterization tests (quirks preserved)"
```

---

### Task 3: phrases.yaml 格式说明文档

**Files:**
- Create: `F:\soft\00selfmade\fluxphrase\docs\phrases-yaml-format-guide.md`
- 只读参照: `F:\soft\00selfmade\rime_claude\WeaselServer\PhrasesDialogIPC.cpp:361-486`、`F:\soft\00selfmade\rime_claude\include\FluxingPipeProtocol.h:61-64`

**Interfaces:**
- Consumes: Task 2 的 codec 行为（测试已锁定）。
- Produces: 格式说明文档（M0 验收项「格式说明文档落盘」；Task 7 定案与 M2 导入导出 UI 的引用依据）。

- [ ] **Step 1: 写文档（完整内容如下，直接落盘）**

`docs\phrases-yaml-format-guide.md`：

```markdown
# Fluxing phrases.yaml 格式说明（M0 盘点）

> 证据源（只读）：`F:\soft\00selfmade\rime_claude\WeaselServer\PhrasesDialogIPC.cpp`
> （YamlTrim/YamlUnquote 361-379；LoadPhrasesFromYaml 383-452；SavePhrasesToYaml 454-486）
> 与 `F:\soft\00selfmade\rime_claude\include\FluxingPipeProtocol.h:61-64`（PipePhrase）。
> 本文所有行为描述均已在 FluxPhrase 逐字移植 codec 的表征测试中锁定
> （`test/test_fluxing_codec.cpp`、`test/test_tolerance_gate.cpp`）。

## 1. 文件位置与编码

- 位置：`%APPDATA%\Fluxing\phrases.yaml`（Fluxing 用户目录）。
- 保存编码：UTF-8 **带 BOM**（EF BB BF），行尾 **CRLF**，每行以 CRLF 结束（含最后一行）。
- 加载编码：先剥 BOM（若存在），再 MultiByteToWideChar(CP_UTF8) 整体转 UTF-16；按 `\n` 切行、剥行尾 `\r`。无 BOM 的 UTF-8 文件同样可读。

## 2. 数据模型

```cpp
struct PipePhrase { std::wstring text; std::wstring category; /*空=无分类*/ };
```

文件是条目的平铺列表，每条最多两个字段：`category`（可选，空=无分类）与 `text`。**单级分类**，无 id/排序/时间戳/编码字段。

## 3. 保存规则（SavePhrasesToYaml，454-486）

1. 先写 BOM。
2. 逐条目：
   - `category` 非空 → 两行：`- category: "<分类名>"` + `  text: "<文本>"`；
   - 否则 `text` 非空 → 一行：`- text: "<文本>"`；
   - 两者皆空 → **跳过该条目**。
3. 值一律用双引号包裹，**引号内不做任何转义**（内嵌双引号原样写出）。
4. 每行追加 CRLF；binary|trunc 写盘，返回 f.good()。

## 4. 加载规则（LoadPhrasesFromYaml，383-452）

1. 文件打不开 → 返回 false（唯一返回 false 的路径）。
2. 剥 BOM → UTF-8 转宽字符。
3. 逐行：YamlTrim（剥两端空格/\t/\r）后为空或以 `#` 开头 → 跳过（**不重置 inPhrase 状态**）。
4. 行以 `- ` 或 `-\t` 开头 → 把上一条 cur 推入结果（若 inPhrase），cur 重置，inPhrase=true；其余部分匹配前缀 `category:`（9 字符）或 `text:`（5 字符）→ YamlUnquote 取值。
5. 否则若 inPhrase：匹配 `category:`/`text:` 前缀 → 取值；**兜底（443-446）：任何非空、非 `-` 开头、非 `#` 开头的未知行 → 整行覆盖 cur.text**。
6. 文件结束把最后一条 cur 推入（若 inPhrase）。
7. **空文件、纯垃圾文件也返回 true**（可能得到 0 条或幻影条目）。
8. YamlUnquote（370-379）：trim 后首尾同为 `"` 或同为 `'` → 剥一对外层引号；**无转义处理**；引号内首尾空白保留。

## 5. 已知 quirk / 变体（闸门夹具 G1–G8 实证）

| # | 输入形态 | 实际行为 | 后果 |
|---|---|---|---|
| G1 | 标准两行/一行条目 | 正常解析 | 基线 |
| G2 | 条目内未知字段行（如 `  id: 5`） | 整行覆盖 text（text 变成 `id: 5`） | **字段污染** |
| G3 | 条目列表后顶层扩展节（如 `fluxphrase:` + `  version: 1`） | 扩展节行持续覆盖最后一条 text（最后一行胜出） | **尾条目污染** |
| G4 | 扩展节内含 `- ` 行（如 `  - name: x`） | 被当作新条目起点，派生**幻影条目**（前一条 text 变成 `fluxphrase:`，新条目全空） | **幻影条目** |
| G5 | 注释型扩展（`  # fluxphrase: ...`） | 加载容忍（注释跳过、状态不重置）；**保存必丢注释** | 只能作辅助说明，不能承载结构化数据 |
| G6 | 多行文本（引号内跨行） | 按行切断，第二行起走兜底覆盖；text 变成 `line2"` 之类残片 | **多行必坏**；文本必须单行 |
| G7 | 引号内首尾空白 / 内嵌引号 | 空白保留；内嵌引号剥一对后稳定往返 | 可用，但保存不转义 ⇒ 非 Fluxing 解析器可能误读 |
| G8 | `- text: ""` 空文本条目 | 加载保留空条目；保存跳过 | 加载/保存不对称 |

## 6. 单行文本边界

text 必须是**单行**字符串。任何 `\n`/`\r` 都会破坏条目结构（G6）。FluxPhrase 导入时含换行的文本按 Fluxing 行为解析（残片），导出时 UI 必须提示「多行文本不被 Fluxing 支持」（M2 落实）。

## 7. 超集存储推断（静态，待 Task 7 闸门实证定案）

在 phrases.yaml 中追加 `fluxphrase:` 扩展节（分类表/id/排序/时间戳）会被 G2/G3/G4 机制污染或派生幻影条目 ⇒ **大概率不容忍**（v2 §4.2 静态推断）。注释型扩展加载容忍但保存必丢（G5）⇒ 有损往返无论如何存在，必须在文档与 UI 明示。定案见 `docs/storage-design-decision.md`。

## 8. FluxPhrase 侧口径

- FluxPhrase 自用 `library.yaml`（yaml-cpp，UTF-8 无 BOM，version: 1），与本格式**不同文件、各存一份**（用户裁决 #2）。
- 互通走转换器：导入按分类名匹配/新建、空分类落默认分类（category_id=0）、去重 content+分类名、code 置空；导出压平取叶子名、默认分类写空、code/排序/时间戳不携带（v2 §4.3）。
```

- [ ] **Step 2: 核对文档与源码行号一致（只读抽查）**

Run（PowerShell，只读）:

```powershell
Select-String -Path 'F:\soft\00selfmade\rime_claude\WeaselServer\PhrasesDialogIPC.cpp' -Pattern 'cur.text = trimmedFull' | ForEach-Object { $_.LineNumber }
```

Expected: 输出 `445`（兜底覆盖行，文档引用 443-446 区间内）。若行号漂移，以实际行号订正文档后再继续。

- [ ] **Step 3: 提交**

```powershell
git add docs/phrases-yaml-format-guide.md
git commit -m "docs(m0): phrases.yaml format specification with quirk table (evidence-backed)"
```

---

### Task 4: 富模型 + library.yaml 持久化

**Files:**
- Create: `F:\soft\00selfmade\fluxphrase\src\phrase-core\include\phrasecore\Model.h`
- Create: `F:\soft\00selfmade\fluxphrase\src\phrase-core\src\Model.cpp`
- Test: `F:\soft\00selfmade\fluxphrase\test\test_model.cpp`

**Interfaces:**
- Consumes: `phrasecore::Utf8ToWide/WideToUtf8`（Task 1）；yaml-cpp（Task 1 vendored，`#include <yaml-cpp/yaml.h>`）。
- Produces:
  - `struct phrasecore::Category { int64_t id; std::wstring name; int64_t parent_id; int sort; };`
  - `struct phrasecore::Phrase { int64_t id; std::wstring content; std::wstring code; int64_t category_id; int sort; int64_t create_time; int64_t update_time; };`
  - `struct phrasecore::Library { std::vector<Category> categories; std::vector<Phrase> phrases; int64_t next_id = 1; ... };` 成员函数签名见下方头文件。
  - `int64_t phrasecore::NowEpochSeconds();`
  - `bool phrasecore::SaveLibrary(const std::wstring& path, const Library& lib);`
  - `bool phrasecore::LoadLibrary(const std::wstring& path, Library& out);`
  - `bool phrasecore::BackupCorruptFile(const std::wstring& path);`

语义定案（执行细节，依据 v2 §4.3/§4.4）：
- **category_id=0 是虚拟默认分类**，不占分类表行，不可删除、不可改名。
- AddPhrase：sort = 同分类内现有 max(sort)+1（保持导入文件顺序）；create_time=update_time=NowEpochSeconds()。
- MovePhrase：目标分类必须存在（0 恒合法）；进入新分类后 sort 重排为该类 max+1。
- DeleteCategory：成员短语 category_id 归 0；**子分类 parent_id 归 0（提升为顶级）**；删除 id=0 返回 false。
- LoadLibrary：version 必须为 1；缺字段给默认值；缺 content 的条目跳过；next_id ≤ max_id 时修正为 max_id+1；YAML 解析异常/根非 map/版本不符 → 先 BackupCorruptFile（best-effort）再返回 false；文件不存在 → false（不备份）。错误日志属 M1 日志框架，M0 以返回值+备份+报告承载（§4.4）。
- library.yaml：UTF-8 **无 BOM**（yaml-cpp Emitter 输出），与 Fluxing 文件明确区分。

- [ ] **Step 1: 写失败测试**

`test\test_model.cpp`：

```cpp
#include "harness.h"
#include "testutil.h"
#include "phrasecore/Model.h"
#include "phrasecore/Utf8.h"
#include <string>

static std::wstring WriteTemp(const std::wstring& name, const std::string& bytes) {
  std::wstring path = testutil::FixturePath(name);
  CHECK(testutil::WriteFileBytes(path, bytes));
  return path;
}
static void RemoveTemp(const std::wstring& path) { DeleteFileW(path.c_str()); }

TEST_CASE(model_phrase_crud) {
  phrasecore::Library lib;
  auto& cat = lib.AddCategory(L"问候", 0);
  auto& p1 = lib.AddPhrase(L"你好", cat.id);
  auto& p2 = lib.AddPhrase(L"早上好", cat.id);
  CHECK_EQ(p1.sort, 1);
  CHECK_EQ(p2.sort, 2);
  CHECK(p1.create_time > 0);
  CHECK_EQ(p1.create_time, p1.update_time);
  CHECK(lib.UpdatePhrase(p1.id, L"您好", L"nh"));
  CHECK_EQ(lib.FindPhrase(p1.id)->content, L"您好");
  CHECK_EQ(lib.FindPhrase(p1.id)->code, L"nh");
  auto& cat2 = lib.AddCategory(L"工作", 0);
  CHECK(lib.MovePhrase(p1.id, cat2.id));
  CHECK_EQ(lib.FindPhrase(p1.id)->category_id, cat2.id);
  CHECK_EQ(lib.FindPhrase(p1.id)->sort, 1);  // 新分类内重排
  CHECK(!lib.MovePhrase(p1.id, 999));         // 目标分类不存在
  CHECK(lib.DeletePhrase(p2.id));
  CHECK(lib.FindPhrase(p2.id) == nullptr);
  CHECK(!lib.DeletePhrase(p2.id));
}

TEST_CASE(model_category_crud_and_delete_fallback) {
  phrasecore::Library lib;
  auto& parent = lib.AddCategory(L"工作", 0);
  auto& child = lib.AddCategory(L"邮件", parent.id);
  auto& p = lib.AddPhrase(L"收到", child.id);
  CHECK(lib.RenameCategory(child.id, L"邮件回复"));
  CHECK_EQ(lib.FindCategory(child.id)->name, L"邮件回复");
  CHECK(lib.DeleteCategory(child.id));
  CHECK_EQ(lib.FindPhrase(p.id)->category_id, (int64_t)0);  // 成员短语归默认
  CHECK(lib.FindCategory(child.id) == nullptr);
  auto& child2 = lib.AddCategory(L"会议", parent.id);
  CHECK(lib.DeleteCategory(parent.id));
  CHECK_EQ(lib.FindCategory(child2.id)->parent_id, (int64_t)0);  // 子分类提升顶级
  CHECK(!lib.DeleteCategory(0));  // 虚拟默认分类不可删
}

TEST_CASE(model_library_roundtrip_no_bom) {
  phrasecore::Library lib;
  auto& c1 = lib.AddCategory(L"问候", 0);
  auto& c2 = lib.AddCategory(L"寒暄", c1.id);
  lib.AddPhrase(L"你好", c1.id);
  lib.AddPhrase(L"久仰", c2.id);
  lib.AddPhrase(L"谢谢", 0);
  std::wstring path = testutil::FixturePath(L"_tmp_lib_rt.yaml");
  CHECK(phrasecore::SaveLibrary(path, lib));
  std::string bytes = testutil::ReadFileBytes(path);
  CHECK(bytes.size() >= 3);
  CHECK(!((unsigned char)bytes[0] == 0xEF && (unsigned char)bytes[1] == 0xBB &&
          (unsigned char)bytes[2] == 0xBF));  // 无 BOM
  CHECK(bytes.find("version: 1") != std::string::npos);
  phrasecore::Library back;
  CHECK(phrasecore::LoadLibrary(path, back));
  CHECK_EQ(back.categories.size(), lib.categories.size());
  CHECK_EQ(back.phrases.size(), lib.phrases.size());
  CHECK_EQ(back.next_id, lib.next_id);
  for (size_t i = 0; i < lib.phrases.size(); ++i) {
    CHECK_EQ(back.phrases[i].id, lib.phrases[i].id);
    CHECK_EQ(back.phrases[i].content, lib.phrases[i].content);
    CHECK_EQ(back.phrases[i].category_id, lib.phrases[i].category_id);
    CHECK_EQ(back.phrases[i].sort, lib.phrases[i].sort);
    CHECK_EQ(back.phrases[i].create_time, lib.phrases[i].create_time);
  }
  CHECK_EQ(back.categories[1].parent_id, c1.id);
  RemoveTemp(path);
}

TEST_CASE(model_load_defaults_and_skip_no_content) {
  std::wstring path = WriteTemp(L"_tmp_lib_min.yaml",
      "version: 1\nphrases:\n  - content: \"你好\"\n  - id: 9\n");
  phrasecore::Library lib;
  CHECK(phrasecore::LoadLibrary(path, lib));
  CHECK_EQ(lib.phrases.size(), (size_t)1);  // 缺 content 的条目跳过
  CHECK_EQ(lib.phrases[0].content, L"你好");
  CHECK_EQ(lib.phrases[0].category_id, (int64_t)0);
  CHECK_EQ(lib.phrases[0].sort, 0);
  CHECK_EQ(lib.next_id, (int64_t)1);
  RemoveTemp(path);
}

TEST_CASE(model_load_next_id_repair) {
  std::wstring path = WriteTemp(L"_tmp_lib_nid.yaml",
      "version: 1\nnext_id: 1\nphrases:\n  - id: 7\n    content: \"x\"\n");
  phrasecore::Library lib;
  CHECK(phrasecore::LoadLibrary(path, lib));
  CHECK_EQ(lib.next_id, (int64_t)8);  // next_id <= max_id 时修正
  RemoveTemp(path);
}

TEST_CASE(model_load_version_mismatch_false) {
  std::wstring path = WriteTemp(L"_tmp_lib_ver.yaml", "version: 2\n");
  phrasecore::Library lib;
  CHECK(!phrasecore::LoadLibrary(path, lib));
  RemoveTemp(path);
  // 清理备份
  WIN32_FIND_DATAW fd;
  std::wstring pattern = path + L".corrupt-*";
  HANDLE h = FindFirstFileW(pattern.c_str(), &fd);
  if (h != INVALID_HANDLE_VALUE) {
    DeleteFileW(testutil::FixturePath(fd.cFileName).c_str());
    FindClose(h);
  }
}

TEST_CASE(model_load_corrupt_negative_and_backup) {
  std::wstring path = WriteTemp(L"_tmp_corrupt.yaml", "{{{ definitely not yaml");
  phrasecore::Library lib;
  CHECK(!phrasecore::LoadLibrary(path, lib));  // 坏样本必须判红（负对照）
  WIN32_FIND_DATAW fd;
  std::wstring pattern = path + L".corrupt-*";
  HANDLE h = FindFirstFileW(pattern.c_str(), &fd);
  CHECK(h != INVALID_HANDLE_VALUE);  // 自动备份存在（§4.4 不静默丢数据）
  if (h != INVALID_HANDLE_VALUE) {
    DeleteFileW(testutil::FixturePath(fd.cFileName).c_str());
    FindClose(h);
  }
  RemoveTemp(path);
}

TEST_CASE(model_load_missing_file_false_no_backup) {
  std::wstring path = testutil::FixturePath(L"_tmp_lib_absent.yaml");
  phrasecore::Library lib;
  CHECK(!phrasecore::LoadLibrary(path, lib));
  WIN32_FIND_DATAW fd;
  HANDLE h = FindFirstFileW((path + L".corrupt-*").c_str(), &fd);
  CHECK(h == INVALID_HANDLE_VALUE);  // 缺文件不产生备份
  if (h != INVALID_HANDLE_VALUE) FindClose(h);
}
```

- [ ] **Step 2: 跑测试验证红**

Run: `pwsh -NoProfile -File tools\build-and-test.ps1`
Expected: 编译失败——`phrasecore/Model.h` 不存在（C1083）。

- [ ] **Step 3: 写头文件与实现**

`src\phrase-core\include\phrasecore\Model.h`：

```cpp
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace phrasecore {

struct Category {
  int64_t id = 0;
  std::wstring name;
  int64_t parent_id = 0;  // 0 = 顶级
  int sort = 0;
};

struct Phrase {
  int64_t id = 0;
  std::wstring content;
  std::wstring code;        // FluxPhrase 自有可选字段；Fluxing 导入无来源，置空
  int64_t category_id = 0;  // 0 = 虚拟默认分类（不占分类表行）
  int sort = 0;
  int64_t create_time = 0;  // epoch 秒
  int64_t update_time = 0;
};

struct Library {
  std::vector<Category> categories;
  std::vector<Phrase> phrases;
  int64_t next_id = 1;

  int64_t AllocId();
  Category* FindCategory(int64_t id);
  const Category* FindCategory(int64_t id) const;
  Category* FindCategoryByName(const std::wstring& name);
  Phrase* FindPhrase(int64_t id);
  const Phrase* FindPhrase(int64_t id) const;

  Phrase& AddPhrase(const std::wstring& content, int64_t category_id);
  bool UpdatePhrase(int64_t id, const std::wstring& content, const std::wstring& code);
  bool DeletePhrase(int64_t id);
  bool MovePhrase(int64_t id, int64_t category_id);

  Category& AddCategory(const std::wstring& name, int64_t parent_id);
  bool RenameCategory(int64_t id, const std::wstring& name);
  bool DeleteCategory(int64_t id);  // 成员短语归 0；子分类提升顶级；id=0 拒绝
};

int64_t NowEpochSeconds();

// library.yaml：UTF-8 无 BOM，version: 1。
bool SaveLibrary(const std::wstring& path, const Library& lib);
bool LoadLibrary(const std::wstring& path, Library& out);

// 损坏文件 best-effort 备份：<path>.corrupt-<epoch>。成功返回 true。
bool BackupCorruptFile(const std::wstring& path);

}  // namespace phrasecore
```

`src\phrase-core\src\Model.cpp`：

```cpp
#include "phrasecore/Model.h"
#include "phrasecore/Utf8.h"
#include <yaml-cpp/yaml.h>
#include <chrono>
#include <cstring>
#include <fstream>

namespace phrasecore {

int64_t NowEpochSeconds() {
  return std::chrono::duration_cast<std::chrono::seconds>(
             std::chrono::system_clock::now().time_since_epoch())
      .count();
}

int64_t Library::AllocId() { return next_id++; }

Category* Library::FindCategory(int64_t id) {
  for (auto& c : categories)
    if (c.id == id) return &c;
  return nullptr;
}

const Category* Library::FindCategory(int64_t id) const {
  for (const auto& c : categories)
    if (c.id == id) return &c;
  return nullptr;
}

Category* Library::FindCategoryByName(const std::wstring& name) {
  for (auto& c : categories)
    if (c.name == name) return &c;
  return nullptr;
}

Phrase* Library::FindPhrase(int64_t id) {
  for (auto& p : phrases)
    if (p.id == id) return &p;
  return nullptr;
}

const Phrase* Library::FindPhrase(int64_t id) const {
  for (const auto& p : phrases)
    if (p.id == id) return &p;
  return nullptr;
}

Phrase& Library::AddPhrase(const std::wstring& content, int64_t category_id) {
  Phrase p;
  p.id = AllocId();
  p.content = content;
  p.category_id = category_id;
  int max_sort = 0;
  for (const auto& q : phrases)
    if (q.category_id == category_id && q.sort > max_sort) max_sort = q.sort;
  p.sort = max_sort + 1;
  p.create_time = NowEpochSeconds();
  p.update_time = p.create_time;
  phrases.push_back(std::move(p));
  return phrases.back();
}

bool Library::UpdatePhrase(int64_t id, const std::wstring& content,
                           const std::wstring& code) {
  Phrase* p = FindPhrase(id);
  if (!p) return false;
  p->content = content;
  p->code = code;
  p->update_time = NowEpochSeconds();
  return true;
}

bool Library::DeletePhrase(int64_t id) {
  for (auto it = phrases.begin(); it != phrases.end(); ++it) {
    if (it->id == id) {
      phrases.erase(it);
      return true;
    }
  }
  return false;
}

bool Library::MovePhrase(int64_t id, int64_t category_id) {
  Phrase* p = FindPhrase(id);
  if (!p) return false;
  if (category_id != 0 && !FindCategory(category_id)) return false;
  p->category_id = category_id;
  int max_sort = 0;
  for (const auto& q : phrases)
    if (q.category_id == category_id && q.id != id && q.sort > max_sort)
      max_sort = q.sort;
  p->sort = max_sort + 1;
  p->update_time = NowEpochSeconds();
  return true;
}

Category& Library::AddCategory(const std::wstring& name, int64_t parent_id) {
  Category c;
  c.id = AllocId();
  c.name = name;
  c.parent_id = parent_id;
  int max_sort = 0;
  for (const auto& q : categories)
    if (q.parent_id == parent_id && q.sort > max_sort) max_sort = q.sort;
  c.sort = max_sort + 1;
  categories.push_back(std::move(c));
  return categories.back();
}

bool Library::RenameCategory(int64_t id, const std::wstring& name) {
  Category* c = FindCategory(id);
  if (!c || id == 0) return false;
  c->name = name;
  return true;
}

bool Library::DeleteCategory(int64_t id) {
  if (id == 0) return false;  // 虚拟默认分类不可删
  for (auto it = categories.begin(); it != categories.end(); ++it) {
    if (it->id == id) {
      for (auto& c : categories)
        if (c.parent_id == id) c.parent_id = 0;  // 子分类提升顶级
      for (auto& p : phrases)
        if (p.category_id == id) p.category_id = 0;  // 成员短语归默认
      categories.erase(it);
      return true;
    }
  }
  return false;
}

bool BackupCorruptFile(const std::wstring& path) {
  std::wstring backup = path + L".corrupt-" + std::to_wstring(NowEpochSeconds());
  return CopyFileW(path.c_str(), backup.c_str(), FALSE) != 0;
}

bool SaveLibrary(const std::wstring& path, const Library& lib) {
  YAML::Emitter out;
  out << YAML::BeginMap;
  out << YAML::Key << "version" << YAML::Value << 1;
  out << YAML::Key << "next_id" << YAML::Value << lib.next_id;
  out << YAML::Key << "categories" << YAML::Value << YAML::BeginSeq;
  for (const auto& c : lib.categories) {
    out << YAML::BeginMap;
    out << YAML::Key << "id" << YAML::Value << c.id;
    out << YAML::Key << "name" << YAML::Value << WideToUtf8(c.name);
    out << YAML::Key << "parent_id" << YAML::Value << c.parent_id;
    out << YAML::Key << "sort" << YAML::Value << c.sort;
    out << YAML::EndMap;
  }
  out << YAML::EndSeq;
  out << YAML::Key << "phrases" << YAML::Value << YAML::BeginSeq;
  for (const auto& p : lib.phrases) {
    out << YAML::BeginMap;
    out << YAML::Key << "id" << YAML::Value << p.id;
    out << YAML::Key << "content" << YAML::Value << WideToUtf8(p.content);
    out << YAML::Key << "code" << YAML::Value << WideToUtf8(p.code);
    out << YAML::Key << "category_id" << YAML::Value << p.category_id;
    out << YAML::Key << "sort" << YAML::Value << p.sort;
    out << YAML::Key << "create_time" << YAML::Value << p.create_time;
    out << YAML::Key << "update_time" << YAML::Value << p.update_time;
    out << YAML::EndMap;
  }
  out << YAML::EndSeq;
  out << YAML::EndMap;
  if (!out.good()) return false;
  std::ofstream f(path, std::ios::binary | std::ios::trunc);
  if (!f) return false;
  const char* data = out.c_str();
  f.write(data, (std::streamsize)std::strlen(data));
  f.put('\n');
  return f.good();
}

bool LoadLibrary(const std::wstring& path, Library& out) {
  std::ifstream f(path, std::ios::binary);
  if (!f) return false;  // 缺文件：false，不备份
  try {
    YAML::Node root = YAML::Load(f);
    if (!root.IsMap()) {
      BackupCorruptFile(path);
      return false;
    }
    if (!root["version"] || root["version"].as<int>() != 1) {
      BackupCorruptFile(path);
      return false;
    }
    Library tmp;
    if (root["next_id"]) tmp.next_id = root["next_id"].as<int64_t>();
    if (root["categories"] && root["categories"].IsSequence()) {
      for (const auto& n : root["categories"]) {
        if (!n.IsMap()) continue;
        Category c;
        if (n["id"]) c.id = n["id"].as<int64_t>();
        if (n["name"]) c.name = Utf8ToWide(n["name"].as<std::string>());
        if (n["parent_id"]) c.parent_id = n["parent_id"].as<int64_t>();
        if (n["sort"]) c.sort = n["sort"].as<int>();
        tmp.categories.push_back(std::move(c));
      }
    }
    if (root["phrases"] && root["phrases"].IsSequence()) {
      for (const auto& n : root["phrases"]) {
        if (!n.IsMap()) continue;
        if (!n["content"]) continue;  // 缺 content 的条目跳过
        Phrase p;
        if (n["id"]) p.id = n["id"].as<int64_t>();
        p.content = Utf8ToWide(n["content"].as<std::string>());
        if (n["code"]) p.code = Utf8ToWide(n["code"].as<std::string>());
        if (n["category_id"]) p.category_id = n["category_id"].as<int64_t>();
        if (n["sort"]) p.sort = n["sort"].as<int>();
        if (n["create_time"]) p.create_time = n["create_time"].as<int64_t>();
        if (n["update_time"]) p.update_time = n["update_time"].as<int64_t>();
        tmp.phrases.push_back(std::move(p));
      }
    }
    int64_t max_id = 0;
    for (const auto& c : tmp.categories)
      if (c.id > max_id) max_id = c.id;
    for (const auto& p : tmp.phrases)
      if (p.id > max_id) max_id = p.id;
    if (tmp.next_id <= max_id) tmp.next_id = max_id + 1;
    out = std::move(tmp);
    return true;
  } catch (const YAML::Exception&) {
    BackupCorruptFile(path);
    return false;
  }
}

}  // namespace phrasecore
```

- [ ] **Step 4: 跑测试验证绿**

Run: `pwsh -NoProfile -File tools\build-and-test.ps1`
Expected: 退出码 0；末行 `== 22 tests, 0 failed ==`（14 + 8 model）。`model_load_corrupt_negative_and_backup` 必须 OK（坏样本判红 + 备份存在）。

- [ ] **Step 5: 提交**

```powershell
git add src/phrase-core/include/phrasecore/Model.h src/phrase-core/src/Model.cpp test/test_model.cpp
git commit -m "feat(m0): rich model CRUD + library.yaml persistence with corrupt-file backup (negative control green)"
```

---

### Task 5: 搜索与排序（含 5000 条性能闸门）

**Files:**
- Create: `F:\soft\00selfmade\fluxphrase\src\phrase-core\include\phrasecore\Search.h`
- Create: `F:\soft\00selfmade\fluxphrase\src\phrase-core\src\Search.cpp`
- Test: `F:\soft\00selfmade\fluxphrase\test\test_search.cpp`

**Interfaces:**
- Consumes: `phrasecore::Library/Phrase/Category`、`Library::FindCategory(int64_t) const`（Task 4）。
- Produces: `std::vector<const phrasecore::Phrase*> phrasecore::SearchPhrases(const Library& lib, const std::wstring& query, int64_t category_filter = -1);`

语义（v2 §6 P0）：大小写不敏感子串匹配 **content + 真实分类名**；category_filter：-1=全部、0=仅默认分类、其他=仅该分类；**默认分类（0）不贡献分类名**；空 query = 范围内全量；结果排序 sort 升序、tie 时 id 升序。性能闸门：≤50ms @ 5,000 条（§8），超标即阻塞。

- [ ] **Step 1: 写失败测试**

`test\test_search.cpp`：

```cpp
#include "harness.h"
#include "phrasecore/Search.h"
#include <chrono>
#include <cstdio>
#include <string>

static phrasecore::Library MakeSmallLib() {
  phrasecore::Library lib;
  auto& c1 = lib.AddCategory(L"问候", 0);
  auto& c2 = lib.AddCategory(L"工作", 0);
  lib.AddPhrase(L"你好", c1.id);
  lib.AddPhrase(L"早上好", c1.id);
  lib.AddPhrase(L"收到", c2.id);
  lib.AddPhrase(L"谢谢", 0);
  lib.AddPhrase(L"HELLO", 0);
  return lib;
}

TEST_CASE(search_case_insensitive_substring) {
  auto lib = MakeSmallLib();
  auto hits = phrasecore::SearchPhrases(lib, L"hello", -1);
  CHECK_EQ(hits.size(), (size_t)1);
  CHECK_EQ(hits[0]->content, L"HELLO");
  auto hits2 = phrasecore::SearchPhrases(lib, L"好", -1);
  CHECK_EQ(hits2.size(), (size_t)2);  // 你好 + 早上好
}

TEST_CASE(search_matches_real_category_name) {
  auto lib = MakeSmallLib();
  auto hits = phrasecore::SearchPhrases(lib, L"问候", -1);
  CHECK_EQ(hits.size(), (size_t)2);  // 分类名命中其成员短语
}

TEST_CASE(search_default_category_contributes_no_name) {
  auto lib = MakeSmallLib();
  auto hits = phrasecore::SearchPhrases(lib, L"默认", -1);
  CHECK(hits.empty());  // category 0 是虚拟分类，不贡献名字
}

TEST_CASE(search_category_filter) {
  auto lib = MakeSmallLib();
  auto c1 = lib.FindCategoryByName(L"问候");
  auto hits = phrasecore::SearchPhrases(lib, L"", c1->id);
  CHECK_EQ(hits.size(), (size_t)2);
  auto def = phrasecore::SearchPhrases(lib, L"", 0);
  CHECK_EQ(def.size(), (size_t)2);  // 谢谢 + HELLO
  auto all = phrasecore::SearchPhrases(lib, L"", -1);
  CHECK_EQ(all.size(), (size_t)5);
}

TEST_CASE(search_order_sort_then_id) {
  auto lib = MakeSmallLib();
  // 人为制造同 sort：直接改字段，验证 tie 时按 id 升序
  lib.phrases[0].sort = 1;
  lib.phrases[1].sort = 1;
  auto hits = phrasecore::SearchPhrases(lib, L"", -1);
  CHECK(hits.size() >= 2);
  bool seen_tie = false;
  for (size_t i = 1; i < hits.size(); ++i) {
    CHECK(hits[i - 1]->sort <= hits[i]->sort);
    if (hits[i - 1]->sort == hits[i]->sort) {
      CHECK(hits[i - 1]->id < hits[i]->id);
      seen_tie = true;
    }
  }
  CHECK(seen_tie);
}

TEST_CASE(search_perf_5000_within_50ms) {
  phrasecore::Library lib;
  for (int c = 0; c < 50; ++c) {
    auto& cat = lib.AddCategory(L"分类" + std::to_wstring(c), 0);
    for (int i = 0; i < 100; ++i) {
      lib.AddPhrase(L"短语" + std::to_wstring(c * 100 + i) + L"号内容", cat.id);
    }
  }
  CHECK_EQ(lib.phrases.size(), (size_t)5000);

  auto t0 = std::chrono::steady_clock::now();
  auto hits = phrasecore::SearchPhrases(lib, L"短语", -1);
  auto t1 = std::chrono::steady_clock::now();
  double ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
  std::printf("  search_all_ms=%.3f hits=%zu\n", ms, hits.size());
  CHECK_EQ(hits.size(), (size_t)5000);
  CHECK(ms <= 50.0);  // §8 硬闸门；超标即阻塞，不得放宽

  auto t2 = std::chrono::steady_clock::now();
  auto sel = phrasecore::SearchPhrases(lib, L"短语4999", -1);
  auto t3 = std::chrono::steady_clock::now();
  double ms2 = std::chrono::duration<double, std::milli>(t3 - t2).count();
  std::printf("  search_selective_ms=%.3f hits=%zu\n", ms2, sel.size());
  CHECK_EQ(sel.size(), (size_t)1);
  CHECK(ms2 <= 50.0);
}
```

- [ ] **Step 2: 跑测试验证红**

Run: `pwsh -NoProfile -File tools\build-and-test.ps1`
Expected: 编译失败——`phrasecore/Search.h` 不存在（C1083）。

- [ ] **Step 3: 写实现**

`src\phrase-core\include\phrasecore\Search.h`：

```cpp
#pragma once
#include "phrasecore/Model.h"
#include <vector>

namespace phrasecore {

// category_filter: -1=全部, 0=仅默认分类, 其他=仅该分类。
// 大小写不敏感子串匹配 content + 真实分类名（分类 0 不贡献名字）。
// 空 query = 范围内全量。结果排序：sort 升序，tie 时 id 升序。
std::vector<const Phrase*> SearchPhrases(const Library& lib,
                                         const std::wstring& query,
                                         int64_t category_filter = -1);

}  // namespace phrasecore
```

`src\phrase-core\src\Search.cpp`：

```cpp
#include "phrasecore/Search.h"
#include <algorithm>
#include <cwctype>

namespace phrasecore {

static std::wstring ToLower(const std::wstring& s) {
  std::wstring r = s;
  for (auto& ch : r) ch = (wchar_t)towlower(ch);
  return r;
}

std::vector<const Phrase*> SearchPhrases(const Library& lib,
                                         const std::wstring& query,
                                         int64_t category_filter) {
  std::wstring q = ToLower(query);
  std::vector<const Phrase*> hits;
  for (const auto& p : lib.phrases) {
    if (category_filter != -1 && p.category_id != category_filter) continue;
    if (!q.empty()) {
      bool matched = ToLower(p.content).find(q) != std::wstring::npos;
      if (!matched && p.category_id != 0) {
        const Category* c = lib.FindCategory(p.category_id);
        if (c && ToLower(c->name).find(q) != std::wstring::npos) matched = true;
      }
      if (!matched) continue;
    }
    hits.push_back(&p);
  }
  std::sort(hits.begin(), hits.end(), [](const Phrase* a, const Phrase* b) {
    if (a->sort != b->sort) return a->sort < b->sort;
    return a->id < b->id;
  });
  return hits;
}

}  // namespace phrasecore
```

- [ ] **Step 4: 跑测试验证绿（性能数字记入报告）**

Run: `pwsh -NoProfile -File tools\build-and-test.ps1`
Expected: 退出码 0；末行 `== 28 tests, 0 failed ==`（22 + 6 search）；输出含 `search_all_ms=` 与 `search_selective_ms=` 两行实测毫秒数（均 ≤50）。把这两个数字抄进 Task 7 的 M0-report。若 >50ms：阻塞，报告用户，不得放宽阈值。

- [ ] **Step 5: 提交**

```powershell
git add src/phrase-core/include/phrasecore/Search.h src/phrase-core/src/Search.cpp test/test_search.cpp
git commit -m "feat(m0): case-insensitive search over content+category name, 5000-phrase perf gate green"
```

---

### Task 6: 导入导出转换器 + 样本夹具

**Files:**
- Create: `F:\soft\00selfmade\fluxphrase\src\phrase-core\include\phrasecore\Converter.h`
- Create: `F:\soft\00selfmade\fluxphrase\src\phrase-core\src\Converter.cpp`
- Create: `F:\soft\00selfmade\fluxphrase\test\fixtures\sample-phrases.yaml`（自造夹具，入库）
- Test: `F:\soft\00selfmade\fluxphrase\test\test_converter.cpp`

**Interfaces:**
- Consumes: `FluxingPhrase/LoadFluxingYaml/SaveFluxingYaml`（Task 2）；`Library/Category/Phrase` 及 `FindCategoryByName/AddCategory/AddPhrase`（Task 4）；`testutil::FileExists/FixturePath`（Task 1）。
- Produces:
  - `struct phrasecore::ImportReport { int imported; int skipped_duplicate; int skipped_empty; int categories_created; };`
  - `phrasecore::ImportReport phrasecore::ImportFluxing(Library& lib, const std::vector<FluxingPhrase>& src);`
  - `std::vector<phrasecore::FluxingPhrase> phrasecore::ExportFluxing(const Library& lib);`

映射规则（v2 §4.3 逐字口径）：
- 导入：text→content；**code 置空（无来源）**；分类按名**精确匹配**（区分大小写）已有分类，无匹配自动新建顶级；空分类→category_id=0；原文件顺序→sort（AddPhrase 天然保证）；时间戳=导入时刻；id 新生成；去重键 = content+category_id（等价 content+分类名）；空 text 跳过；报告计数。
- 导出：content→text；分类名取**叶子名**（多级压平）；默认分类写空；顺序 = 默认分类 0 先，其余分类按 (sort,id)，类内短语按 (sort,id)；空 content 跳过；**category_id 非 0 且分类表无对应行的孤儿短语不导出**（无法产生分类名；正常 CRUD 不会产生孤儿，仅损坏库可能出现——文档注明）；code/排序/时间戳/层级不携带（有损，UI 明示属 M2）。

- [ ] **Step 1: 生成自造样本夹具（BOM+CRLF，4 条/2 分类）**

```powershell
$ErrorActionPreference = 'Stop'
$content = @'
- category: "问候"
  text: "你好"
- category: "问候"
  text: "早上好"
- category: "工作"
  text: "收到，马上处理"
- text: "谢谢"
'@
$content = ($content -replace "`r?`n", "`r`n") + "`r`n"
$bytes = [byte[]](0xEF,0xBB,0xBF) + [System.Text.Encoding]::UTF8.GetBytes($content)
New-Item -ItemType Directory -Force -Path "F:\soft\00selfmade\fluxphrase\test\fixtures" | Out-Null
[System.IO.File]::WriteAllBytes("F:\soft\00selfmade\fluxphrase\test\fixtures\sample-phrases.yaml", $bytes)
```

Expected: 文件存在；前 3 字节 EF BB BF；行尾 CRLF。此夹具是自造数据，不碰真实用户文件。

- [ ] **Step 2: 写失败测试**

`test\test_converter.cpp`：

```cpp
#include "harness.h"
#include "testutil.h"
#include "phrasecore/Converter.h"
#include "phrasecore/FluxingCodec.h"
#include <algorithm>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

// 往返比较用：两侧都过滤空 text、排序、去重（防真实文件重复条目误判）。
static std::vector<std::pair<std::wstring, std::wstring>> NormalizedPairs(
    const std::vector<phrasecore::FluxingPhrase>& v) {
  std::vector<std::pair<std::wstring, std::wstring>> out;
  for (const auto& p : v)
    if (!p.text.empty()) out.emplace_back(p.text, p.category);
  std::sort(out.begin(), out.end());
  out.erase(std::unique(out.begin(), out.end()), out.end());
  return out;
}

TEST_CASE(converter_import_basic_counts) {
  phrasecore::Library lib;
  std::vector<phrasecore::FluxingPhrase> src = {
      {L"你好", L"问候"}, {L"早上好", L"问候"}, {L"收到", L"工作"},
      {L"谢谢", L""},     {L"", L"问候"},       {L"你好", L"问候"}};
  auto r = phrasecore::ImportFluxing(lib, src);
  CHECK_EQ(r.imported, 4);
  CHECK_EQ(r.skipped_empty, 1);
  CHECK_EQ(r.skipped_duplicate, 1);
  CHECK_EQ(r.categories_created, 2);
  CHECK_EQ(lib.phrases.size(), (size_t)4);
  for (const auto& p : lib.phrases) CHECK(p.code.empty());  // code 无来源
  auto* cat = lib.FindCategoryByName(L"问候");
  CHECK(cat != nullptr);
  CHECK_EQ(cat->parent_id, (int64_t)0);  // 新建顶级
  // 原文件顺序 → sort
  CHECK_EQ(lib.phrases[0].sort, 1);
  CHECK_EQ(lib.phrases[1].sort, 2);
}

TEST_CASE(converter_export_flatten_leaf_name_and_order) {
  phrasecore::Library lib;
  auto& work = lib.AddCategory(L"工作", 0);
  auto& mail = lib.AddCategory(L"邮件", work.id);  // 二级
  lib.AddPhrase(L"会议通知", mail.id);
  lib.AddPhrase(L"周报", work.id);
  lib.AddPhrase(L"谢谢", 0);
  auto out = phrasecore::ExportFluxing(lib);
  CHECK_EQ(out.size(), (size_t)3);
  CHECK_EQ(out[0].text, L"谢谢");       // 默认分类先
  CHECK(out[0].category.empty());       // 默认分类写空
  CHECK_EQ(out[1].text, L"周报");       // 工作 sort=1,id 小
  CHECK_EQ(out[1].category, L"工作");
  CHECK_EQ(out[2].text, L"会议通知");   // 邮件叶子名（不带父级路径）
  CHECK_EQ(out[2].category, L"邮件");
}

TEST_CASE(converter_orphan_phrase_not_exported) {
  phrasecore::Library lib;
  lib.AddPhrase(L"正常", 0);
  phrasecore::Phrase orphan;
  orphan.id = lib.AllocId();
  orphan.content = L"孤儿";
  orphan.category_id = 999;  // 分类表无此行
  lib.phrases.push_back(orphan);
  auto out = phrasecore::ExportFluxing(lib);
  CHECK_EQ(out.size(), (size_t)1);
  CHECK_EQ(out[0].text, L"正常");
}

TEST_CASE(converter_roundtrip_multiset) {
  std::vector<phrasecore::FluxingPhrase> src = {
      {L"你好", L"问候"}, {L"你好", L"问候"},  // 重复
      {L"早上好", L"问候"}, {L"谢谢", L""}, {L"", L"工作"}};
  phrasecore::Library lib;
  phrasecore::ImportFluxing(lib, src);
  auto exported = phrasecore::ExportFluxing(lib);
  CHECK_EQ(NormalizedPairs(src), NormalizedPairs(exported));
}

TEST_CASE(converter_sample_fixture) {
  std::wstring path = testutil::FixturePath(L"sample-phrases.yaml");
  CHECK(testutil::FileExists(path));
  std::vector<phrasecore::FluxingPhrase> src;
  CHECK(phrasecore::LoadFluxingYaml(path, src));
  CHECK_EQ(src.size(), (size_t)4);
  phrasecore::Library lib;
  auto r = phrasecore::ImportFluxing(lib, src);
  CHECK_EQ(r.imported, 4);
  CHECK_EQ(r.categories_created, 2);
  auto out = phrasecore::ExportFluxing(lib);
  CHECK_EQ(out.size(), (size_t)4);
  CHECK_EQ(out[0].text, L"谢谢");  // 导出首条 = 无分类短语
  CHECK(out[0].category.empty());
  CHECK_EQ(NormalizedPairs(src), NormalizedPairs(out));
}

TEST_CASE(converter_real_sample_roundtrip_or_skip) {
  std::wstring path = testutil::FixturePath(L"real-phrases-sample.yaml");
  if (!testutil::FileExists(path)) {
    std::printf("[SKIP] real-phrases-sample.yaml absent (Task 9 copies it if available)\n");
    return;  // 不判失败
  }
  std::vector<phrasecore::FluxingPhrase> src;
  CHECK(phrasecore::LoadFluxingYaml(path, src));
  phrasecore::Library lib;
  phrasecore::ImportFluxing(lib, src);
  auto out = phrasecore::ExportFluxing(lib);
  CHECK_EQ(NormalizedPairs(src), NormalizedPairs(out));
}
```

- [ ] **Step 3: 跑测试验证红**

Run: `pwsh -NoProfile -File tools\build-and-test.ps1`
Expected: 编译失败——`phrasecore/Converter.h` 不存在（C1083）。

- [ ] **Step 4: 写实现**

`src\phrase-core\include\phrasecore\Converter.h`：

```cpp
#pragma once
#include "phrasecore/FluxingCodec.h"
#include "phrasecore/Model.h"
#include <vector>

namespace phrasecore {

struct ImportReport {
  int imported = 0;
  int skipped_duplicate = 0;
  int skipped_empty = 0;
  int categories_created = 0;
};

// Fluxing 平铺条目 → 富模型。分类名精确匹配/新建顶级；空分类→0；
// 去重键 content+category_id；code 置空；时间戳=导入时刻。
ImportReport ImportFluxing(Library& lib, const std::vector<FluxingPhrase>& src);

// 富模型 → Fluxing 平铺条目（有损：code/排序/时间戳/层级不携带）。
// 顺序：默认分类 0 先，分类按 (sort,id)，类内短语按 (sort,id)。
// 叶子名压平；空 content 跳过；孤儿分类短语不导出。
std::vector<FluxingPhrase> ExportFluxing(const Library& lib);

}  // namespace phrasecore
```

`src\phrase-core\src\Converter.cpp`：

```cpp
#include "phrasecore/Converter.h"
#include <algorithm>

namespace phrasecore {

ImportReport ImportFluxing(Library& lib, const std::vector<FluxingPhrase>& src) {
  ImportReport report;
  for (const auto& s : src) {
    if (s.text.empty()) {
      ++report.skipped_empty;
      continue;
    }
    int64_t cat_id = 0;
    if (!s.category.empty()) {
      Category* c = lib.FindCategoryByName(s.category);
      if (!c) {
        c = &lib.AddCategory(s.category, 0);
        ++report.categories_created;
      }
      cat_id = c->id;
    }
    bool dup = false;
    for (const auto& p : lib.phrases) {
      if (p.category_id == cat_id && p.content == s.text) {
        dup = true;
        break;
      }
    }
    if (dup) {
      ++report.skipped_duplicate;
      continue;
    }
    lib.AddPhrase(s.text, cat_id);
    ++report.imported;
  }
  return report;
}

std::vector<FluxingPhrase> ExportFluxing(const Library& lib) {
  std::vector<const Category*> cats;
  for (const auto& c : lib.categories) cats.push_back(&c);
  std::sort(cats.begin(), cats.end(), [](const Category* a, const Category* b) {
    if (a->sort != b->sort) return a->sort < b->sort;
    return a->id < b->id;
  });
  std::vector<FluxingPhrase> out;
  auto emit = [&](int64_t cat_id, const std::wstring& name) {
    std::vector<const Phrase*> ps;
    for (const auto& p : lib.phrases)
      if (p.category_id == cat_id && !p.content.empty()) ps.push_back(&p);
    std::sort(ps.begin(), ps.end(), [](const Phrase* a, const Phrase* b) {
      if (a->sort != b->sort) return a->sort < b->sort;
      return a->id < b->id;
    });
    for (const auto* p : ps) out.push_back({p->content, name});
  };
  emit(0, L"");  // 默认分类先，写空
  for (const auto* c : cats) emit(c->id, c->name);  // 叶子名
  return out;
}

}  // namespace phrasecore
```

- [ ] **Step 5: 跑测试验证绿**

Run: `pwsh -NoProfile -File tools\build-and-test.ps1`
Expected: 退出码 0；末行 `== 34 tests, 0 failed ==`（28 + 6 converter）；real_sample 测试输出 `[SKIP]`（Task 9 才复制真实副本）或 OK。

- [ ] **Step 6: 提交**

```powershell
git add src/phrase-core/include/phrasecore/Converter.h src/phrase-core/src/Converter.cpp test/test_converter.cpp test/fixtures/sample-phrases.yaml
git commit -m "feat(m0): bidirectional Fluxing converter with lossy-export rules + self-made sample fixture"
```

---

### Task 7: 超集容忍度闸门 + 判别力变异 + 存储定案 + M0 报告初版

**Files:**
- Test: `F:\soft\00selfmade\fluxphrase\test\test_tolerance_gate.cpp`
- Create: `F:\soft\00selfmade\fluxphrase\docs\storage-design-decision.md`
- Create: `F:\soft\00selfmade\fluxphrase\docs\reports\M0-report.md`（初版；Task 9 终版）
- Modify（临时变异，必须还原）: `F:\soft\00selfmade\fluxphrase\src\phrase-core\src\FluxingCodec.cpp`（BOM 行）

**Interfaces:**
- Consumes: `LoadFluxingYaml/SaveFluxingYaml`（Task 2）；testutil（Task 1）；Task 5 性能数字、Task 2/4/6 测试计数。
- Produces: 闸门判定输出行 `TOLERANCE_VERDICT: SUPERSET_NOT_TOLERATED`（或 `SUPERSET_TOLERATED`）；`docs/storage-design-decision.md`；`docs/reports/M0-report.md`。

判定规则（v2 §4.2）：G2/G3/G4 任一出现污染/幻影 ⇒ **SUPERSET_NOT_TOLERATED** ⇒ 转换器降级为定案（FluxPhrase 自用 library.yaml + 导入导出转换器）。静态推断预期为不容忍；若闸门意外输出 TOLERATED，测试 CHECK 失败 ⇒ 阻塞重审，不得静默改定案。

- [ ] **Step 1: 写闸门测试（G1–G8 自造夹具，精确预期）**

`test\test_tolerance_gate.cpp`：

```cpp
#include "harness.h"
#include "testutil.h"
#include "phrasecore/FluxingCodec.h"
#include <cstdio>
#include <string>
#include <vector>

static std::wstring GateFixture(const std::wstring& name, const std::string& bytes) {
  std::wstring path = testutil::FixturePath(name);
  CHECK(testutil::WriteFileBytes(path, bytes));
  return path;
}
static void GateRemove(const std::wstring& path) { DeleteFileW(path.c_str()); }

TEST_CASE(tolerance_gate_superset_g1_to_g8) {
  using phrasecore::FluxingPhrase;
  std::vector<FluxingPhrase> out;

  // G1 基线：标准条目正常解析
  auto g1 = GateFixture(L"_tmp_gate_g1.yaml",
      "- category: \"\xE9\x97\xAE\xE5\x80\x99\"\r\n  text: \"\xE4\xBD\xA0\xE5\xA5\xBD\"\r\n");
  CHECK(phrasecore::LoadFluxingYaml(g1, out));
  CHECK_EQ(out.size(), (size_t)1);
  CHECK_EQ(out[0].text, L"你好");
  CHECK_EQ(out[0].category, L"问候");
  GateRemove(g1);

  // G2 未知字段行 ⇒ 整行覆盖 text（污染）
  bool g2_polluted = false;
  auto g2 = GateFixture(L"_tmp_gate_g2.yaml",
      "- text: \"\xE4\xBD\xA0\xE5\xA5\xBD\"\r\n  id: 5\r\n");
  CHECK(phrasecore::LoadFluxingYaml(g2, out));
  CHECK_EQ(out.size(), (size_t)1);
  g2_polluted = (out[0].text == L"id: 5");
  CHECK(g2_polluted);
  GateRemove(g2);

  // G3 顶层扩展节 ⇒ 尾条目 text 被最后一行覆盖（污染）
  bool g3_polluted = false;
  auto g3 = GateFixture(L"_tmp_gate_g3.yaml",
      "- text: \"\xE4\xBD\xA0\xE5\xA5\xBD\"\r\nfluxphrase:\r\n  version: 1\r\n");
  CHECK(phrasecore::LoadFluxingYaml(g3, out));
  CHECK_EQ(out.size(), (size_t)1);
  g3_polluted = (out[0].text == L"version: 1");
  CHECK(g3_polluted);
  GateRemove(g3);

  // G4 扩展节内 "- " 行 ⇒ 幻影条目
  bool g4_phantom = false;
  auto g4 = GateFixture(L"_tmp_gate_g4.yaml",
      "- text: \"\xE4\xBD\xA0\xE5\xA5\xBD\"\r\nfluxphrase:\r\n  - name: x\r\n");
  CHECK(phrasecore::LoadFluxingYaml(g4, out));
  CHECK_EQ(out.size(), (size_t)2);
  g4_phantom = (out[0].text == L"fluxphrase:" && out[1].text.empty() &&
                out[1].category.empty());
  CHECK(g4_phantom);
  GateRemove(g4);

  // G5 注释型扩展：加载容忍，保存必丢注释（有损）
  auto g5 = GateFixture(L"_tmp_gate_g5.yaml",
      "- text: \"\xE4\xBD\xA0\xE5\xA5\xBD\"\r\n  # fluxphrase: keep\r\n");
  CHECK(phrasecore::LoadFluxingYaml(g5, out));
  CHECK_EQ(out.size(), (size_t)1);
  CHECK_EQ(out[0].text, L"你好");
  CHECK(phrasecore::SaveFluxingYaml(g5, out));
  std::string saved = testutil::ReadFileBytes(g5);
  CHECK(saved.find('#') == std::string::npos);  // 注释丢失
  CHECK(phrasecore::LoadFluxingYaml(g5, out));
  CHECK_EQ(out.size(), (size_t)1);
  CHECK_EQ(out[0].text, L"你好");
  GateRemove(g5);

  // G6 多行文本必坏：text 变成残片 line2"
  auto g6 = GateFixture(L"_tmp_gate_g6.yaml",
      "- text: \"line1\r\nline2\"\r\n");
  CHECK(phrasecore::LoadFluxingYaml(g6, out));
  CHECK_EQ(out.size(), (size_t)1);
  CHECK_EQ(out[0].text, L"line2\"");
  GateRemove(g6);

  // G7 引号内首尾空白保留 + 内嵌引号稳定往返
  auto g7 = GateFixture(L"_tmp_gate_g7.yaml",
      "- text: \" \xE4\xBD\xA0\xE5\xA5\xBD \"\r\n");
  CHECK(phrasecore::LoadFluxingYaml(g7, out));
  CHECK_EQ(out.size(), (size_t)1);
  CHECK_EQ(out[0].text, L" 你好 ");
  GateRemove(g7);

  // G8 空文本条目：加载保留、保存跳过（不对称）
  auto g8 = GateFixture(L"_tmp_gate_g8.yaml", "- text: \"\"\r\n");
  CHECK(phrasecore::LoadFluxingYaml(g8, out));
  CHECK_EQ(out.size(), (size_t)1);
  CHECK(out[0].text.empty());
  CHECK(phrasecore::SaveFluxingYaml(g8, out));
  CHECK_EQ(testutil::ReadFileBytes(g8), std::string("\xEF\xBB\xBF"));  // 只剩 BOM
  CHECK(phrasecore::LoadFluxingYaml(g8, out));
  CHECK(out.empty());
  GateRemove(g8);

  // 判定（v2 §4.2）：G2/G3/G4 任一污染/幻影 ⇒ 超集不容忍
  bool tolerated = !(g2_polluted || g3_polluted || g4_phantom);
  std::printf("TOLERANCE_VERDICT: %s\n",
              tolerated ? "SUPERSET_TOLERATED" : "SUPERSET_NOT_TOLERATED");
  CHECK(!tolerated);  // 静态推断预期：不容忍。若失败说明 Fluxing 行为已变，阻塞重审。
}
```

注：夹具字节用 UTF-8 硬编码（`\xE9\x97\xAE\xE5\x80\x99`=问候、`\xE4\xBD\xA0\xE5\xA5\xBD`=你好），避免源码编码依赖；文件以 binary 写入，不经任何转换。

- [ ] **Step 2: 跑测试验证绿（闸门判定输出）**

Run: `pwsh -NoProfile -File tools\build-and-test.ps1`
Expected: 退出码 0；末行 `== 35 tests, 0 failed ==`（34 + 1 gate）；输出含 `TOLERANCE_VERDICT: SUPERSET_NOT_TOLERATED`。把该行原文抄进定案文档与 M0-report。

- [ ] **Step 3: 判别力变异——证明 BOM 判据真的能判红**

临时修改 `src\phrase-core\src\FluxingCodec.cpp`，把这一行：

```cpp
  utf8 += "\xEF\xBB\xBF";  // UTF-8 BOM
```

改为：

```cpp
  // utf8 += "\xEF\xBB\xBF";  // UTF-8 BOM  [MUTATION-TEST temporary]
```

Run: `pwsh -NoProfile -File tools\build-and-test.ps1`
Expected: **非零退出码**；`codec_roundtrip_bytes_exact` 判 FAIL（字节级 BOM 断言命中），`tolerance_gate_superset_g1_to_g8` 的 G8 断言也 FAIL。把失败输出（FAIL 行 + 末行计数）抄进 M0-report「判别力证明」节。若变异后测试仍全绿 ⇒ 判据无鉴别力，阻塞排查。

- [ ] **Step 4: 还原变异，重跑验证绿**

把 Step 3 的注释行还原为原行（逐字）：

```cpp
  utf8 += "\xEF\xBB\xBF";  // UTF-8 BOM
```

Run: `pwsh -NoProfile -File tools\build-and-test.ps1`
Expected: 退出码 0；`== 35 tests, 0 failed ==`。确认 `git diff src/phrase-core/src/FluxingCodec.cpp` 为空（还原干净）。

- [ ] **Step 5: 写存储方案定案（完整内容如下）**

`docs\storage-design-decision.md`：

```markdown
# FluxPhrase 存储方案定案（M0 闸门实证）

- 定案日期：执行日（以 M0-report 记录为准）
- 裁决依据：v2 §4.2 验证闸门 + 自造夹具 G1–G8 实证（test/test_tolerance_gate.cpp）
- 闸门输出（原文抄录）：`TOLERANCE_VERDICT: SUPERSET_NOT_TOLERATED`

## 定案

**超集存储方案不成立，转换器降级方案为最终定案**（与 v2 §4.2 静态推断一致，O1 关闭）：

1. FluxPhrase 自用 `library.yaml`（yaml-cpp，UTF-8 无 BOM，version: 1，富模型：分类表/id/排序/时间戳/code）。
2. Fluxing `phrases.yaml` 保持原格式原位置，FluxPhrase **不写入、不扩展**该文件。
3. 两端互通 = 手动导入导出转换器（Task 6）：导入补默认元数据，导出剥离富字段生成纯 Fluxing 文件。
4. **有损往返明示**：Fluxing 侧重新保存会丢注释（G5）；FluxPhrase 导出会丢层级/code/排序/时间戳。M2 导入导出 UI 必须展示损失提示与「导出前自动备份目标文件」选项（v2 §4.3）。

## 证据

| 夹具 | 行为 | 结论 |
|---|---|---|
| G2 | 未知字段行整行覆盖 text（`id: 5`） | 扩展字段污染条目 |
| G3 | 顶层扩展节最后一行覆盖尾条目 text（`version: 1`） | 扩展节污染尾条目 |
| G4 | 扩展节 `- ` 行派生幻影条目 | 扩展节破坏条目列表 |
| G5 | 注释加载容忍、保存必丢 | 注释不能承载结构化数据 |
| G6 | 多行文本必坏 | 文本必须单行 |

源码证据：`F:\soft\00selfmade\rime_claude\WeaselServer\PhrasesDialogIPC.cpp:443-446`（兜底覆盖）、`:418`（注释跳过不重置状态）、`:420-424`（`- ` 即新条目）。

## 判别力证明

BOM 变异测试：注释掉 SaveFluxingYaml 的 BOM 行 → `codec_roundtrip_bytes_exact` 判红 → 还原 → 全绿。证明字节级判据真的能检出缺陷（v2 §10.2）。失败/还原输出见 `docs/reports/M0-report.md`。
```

- [ ] **Step 6: 写 M0-report 初版（结构如下，数字从实际运行输出抄录）**

`docs\reports\M0-report.md`：

```markdown
# M0 测试报告（初版，Task 9 收口为终版）

## 1. 运行环境
- 构建：Release|x64，MSVC v143（或实际回退版本），/MT 静态链接
- 命令：`pwsh -NoProfile -File tools\build-and-test.ps1`
- VS 路径：（抄 Task 1 Step 1 输出）

## 2. 测试计数（抄最终运行末行 `== N tests, M failed ==`）
- N = （实测），M = 0（必须）

## 3. 性能闸门（抄 search_perf 测试输出两行）
- search_all_ms = （实测，≤50 达标）
- search_selective_ms = （实测，≤50 达标）

## 4. 容忍度闸门（抄输出原文）
- TOLERANCE_VERDICT: SUPERSET_NOT_TOLERATED
- 定案：docs/storage-design-decision.md

## 5. 判别力证明（抄变异测试输出）
- 变异后 FAIL 行：（原文）
- 变异后末行计数：（原文，failed > 0）
- 还原后末行计数：== 35 tests, 0 failed ==
- git diff FluxingCodec.cpp 为空：（是/否）

## 6. 真实样本往返（Task 9 填写）
- %APPDATA%\Fluxing\phrases.yaml 存在：（是/否）
- 副本路径：test/fixtures/real-phrases-sample.yaml（只读复制，不入库）
- converter_real_sample_roundtrip_or_skip 结果：（OK / SKIP）

## 7. 验收清单（对照 v2 §7 M0 验收，Task 9 逐项勾选）
- [ ] phrase-core 独立编译通过（R9）
- [ ] 格式说明文档落盘（docs/phrases-yaml-format-guide.md）
- [ ] Fluxing 真实 phrases.yaml 副本导入导出往返无误（或如实记录不存在）
- [ ] 负对照判别力证明（损坏文件判红 + BOM 变异判红）
- [ ] 存储方案定案（docs/storage-design-decision.md）

## 8. 阻塞与待验证
- （如实记录；无则写「无」）
```

- [ ] **Step 7: 提交**

```powershell
git add test/test_tolerance_gate.cpp docs/storage-design-decision.md docs/reports/M0-report.md
git commit -m "feat(m0): superset tolerance gate (NOT_TOLERATED) + BOM mutation proof + storage decision"
```

---

### Task 8: 提取边界盘点（只读 rime_claude）

**Files:**
- Create: `F:\soft\00selfmade\fluxphrase\docs\extraction-boundary-audit.md`
- 只读 inspect: `F:\soft\00selfmade\rime_claude\include\FluxingTextInjector.h` 及其 .cpp、`F:\soft\00selfmade\rime_claude\WeaselServer\ForegroundCapture.h/.cpp`（若存在）、`F:\soft\00selfmade\rime_claude\WeaselUI\FluxingComponents\`、FluxingPhrasesDialog 搜索相关代码

**Interfaces:**
- Consumes: 无代码依赖（纯调研）。
- Produces: `docs/extraction-boundary-audit.md`——M2/M3/M4 提取工作的边界依据（v2 §7 M0 项 2；§6 P0 要求记录 Fluxing 对话框实际搜索能力作参照）。

纪律：rime_claude **只读**；全仓 grep 会超时，必须用窄路径 + glob 过滤；找不到的文件如实记「未找到」，不编造路径。

- [ ] **Step 1: 定位并通读注入器与前台捕获**

```powershell
# 定位 FluxingTextInjector 实现（只读）
Get-ChildItem -Path 'F:\soft\00selfmade\rime_claude' -Recurse -Filter 'FluxingTextInjector.*' -File | Select-Object FullName
# 定位 ForegroundCapture（只读）
Get-ChildItem -Path 'F:\soft\00selfmade\rime_claude\WeaselServer' -Filter 'ForegroundCapture.*' -File | Select-Object FullName
# FluxingComponents 清单（只读）
Get-ChildItem -Path 'F:\soft\00selfmade\rime_claude\WeaselUI\FluxingComponents' -File | Select-Object Name
```

然后 read 命中的头文件与实现文件（FluxingTextInjector.h 全文；其 .cpp 全文；ForegroundCapture.h/.cpp 若存在）。记录：公开 API 签名、依赖的头文件/库、与 IPC/输入法引擎/rime_api 的耦合点（include 了哪些 WeaselServer/WeaselUI 内部头、用了哪些全局单例）。

- [ ] **Step 2: 盘点 FluxingPhrasesDialog 搜索能力（参照）**

用 grep 工具（不是全仓 bash grep）：`pattern="Search|Filter|Find" path="F:\soft\00selfmade\rime_claude\WeaselServer" glob="PhrasesDialog*"`，再 read 命中文件的相关函数。记录：是否大小写不敏感、匹配范围（text/category/两者）、是否子串、有无排序。若对话框无搜索功能，如实记「无搜索，FluxPhrase 搜索为新增能力」。

- [ ] **Step 3: 写盘点文档（结构如下，发现项由 Step 1/2 实读填写）**

`docs\extraction-boundary-audit.md`：

```markdown
# Fluxing 资产提取边界盘点（M0，只读调研）

> 源仓库：F:\soft\00selfmade\rime_claude（只读，status=blocked，不触碰其维护链）
> 纪律：每条结论附源文件路径+行号；未找到的写「未找到」；未验证的写「推断」。

## 1. 边界表

| 模块 | 源路径 | 公开 API（签名） | 依赖 | 耦合点（IPC/引擎/rime/全局单例） | 提取判定 | 目标模块 |
|---|---|---|---|---|---|---|
| FluxingTextInjector | （实读填写） | （签名） | （头/库） | （耦合点或「无」） | 可直接提取 / 需解耦（列明） / 仅参考 | src/text-sender（M4） |
| ForegroundCapture | （实读填写） | （签名） | （头/库） | （耦合点） | （判定） | src/text-sender（M4） |
| FluxingComponents | （文件清单） | （关键类） | （D2D/DWrite 等） | （耦合点） | （判定） | src/ui-components（M2/M3） |
| FluxingPhrasesDialog 搜索 | （实读填写） | （有/无搜索；语义） | — | — | 参照记录 | src/phrase-core Search（已实现，对照差异） |

## 2. 注入器关键事实（已核实部分直接引用）

- InjectText 走 `fluxing::InjectTextWithFallback`（PhrasesDialogIPC.cpp:348-355）：剪贴板+粘贴一次性提交；旧逐字 SendInput ≈3.1ms/字（103 字 ⇒ ~600ms），剪贴板被独占时降级逐字（注释证据 :350-353）。
- AttachThreadInput 已在 v0.19.0.55 删除（v2 F15，证据 PhrasesDialogIPC.cpp:247-274）；悬浮窗备选 = 允许激活+隐藏时恢复前台。

## 3. 提取风险与解耦清单

- （逐条列出：哪个文件 include 了 WeaselServer 内部头、哪个函数依赖全局单例、提取时需要替换/剥离什么；每条附路径+行号）

## 4. 对后续里程碑的输入

- M2（manager-window）：FluxingPhrasesDialog 基座改造范围 =（实读结论）
- M3（ui-float-panel）：FluxingComponents 可复制清单 =（文件列表）；DPI/主题处理位置 =（路径）
- M4（text-sender）：注入器提取判定 + 需补齐的还原/SendInput 模式 =（实读结论）
```

- [ ] **Step 4: 核对证据路径可解析**

对文档中引用的每个 rime_claude 路径跑 `Test-Path`（只读），全部 True；行号引用抽查 1–2 处（Select-String 命中）。不存在的路径订正或删除。

- [ ] **Step 5: 提交**

```powershell
git add docs/extraction-boundary-audit.md
git commit -m "docs(m0): extraction boundary inventory for text-sender/ui-components/manager-window (read-only evidence)"
```

---

### Task 9: M0 验收收口（真实样本副本往返 + 报告终版）

**Files:**
- Modify: `F:\soft\00selfmade\fluxphrase\docs\reports\M0-report.md`（初版 → 终版）
- Create（条件）: `F:\soft\00selfmade\fluxphrase\test\fixtures\real-phrases-sample.yaml`（只读复制，不入库）

**Interfaces:**
- Consumes: 全部前序任务产物；`converter_real_sample_roundtrip_or_skip` 测试（Task 6）。
- Produces: M0 终版报告 + 验收清单勾选 + 收口提交。M0 纯库无界面验收，**不打包 exe**（用户偏好：需装机实测才打包；M0 不适用）。

- [ ] **Step 1: 全量构建 + 测试（Release）**

Run: `pwsh -NoProfile -File tools\build-and-test.ps1`
Expected: 退出码 0；`== 35 tests, 0 failed ==`。记录末行原文。

- [ ] **Step 2: 真实样本只读复制（存在才复制；绝不写回源文件）**

```powershell
$src = Join-Path $env:APPDATA 'Fluxing\phrases.yaml'
if (Test-Path $src) {
  Copy-Item $src 'F:\soft\00selfmade\fluxphrase\test\fixtures\real-phrases-sample.yaml'
  Write-Host "COPIED: $src"
} else {
  Write-Host 'ABSENT: %APPDATA%\Fluxing\phrases.yaml 不存在，如实记录'
}
```

Expected: COPIED 或 ABSENT 之一。源文件只读（Copy-Item 不修改源）。副本已被 .gitignore 排除，不入库。

- [ ] **Step 3: 重跑测试（真实样本往返生效或 SKIP）**

Run: `pwsh -NoProfile -File tools\build-and-test.ps1`
Expected: 退出码 0；若 Step 2 COPIED，`converter_real_sample_roundtrip_or_skip` 输出 `[ OK ]`（真实副本往返 multiset 相等）；若 ABSENT，输出 `[SKIP]` 并在报告如实记录「真实样本不存在，往返验证以自造样本代替，待用户机器有真实文件后补验」。若真实样本往返 FAIL：阻塞，分析是 Fluxing 文件含多行文本/重复条目还是转换器缺陷，报告用户，不得静默放宽判据。

- [ ] **Step 4: 对照 v2 §7 M0 验收清单逐项核对并填写报告终版**

验收原文（v2 §7 M0）：「phrase-core 独立编译通过；格式说明文档落盘；用 Fluxing 真实 phrases.yaml 的副本导入导出往返无误；负对照判别力证明；存储方案定案。」

把 `docs/reports/M0-report.md` 各节数字**从实际运行输出回读**填写（不得凭记忆）：测试计数末行、search_all_ms/search_selective_ms、TOLERANCE_VERDICT 原文、变异 FAIL 行与还原后计数、真实样本 COPIED/ABSENT 与测试结果、VS 路径。逐项勾选第 7 节清单；第 8 节如实写阻塞/待验证（含「真实样本 absent 时待补验」若适用）。M0 六项工作（v2 §7）对应：项1→Task 2/3，项2→Task 8，项3→Task 1/2/4/5/6，项4→Task 7，项5→Task 2/4/6/7 测试，项6→Task 1。

- [ ] **Step 5: 确认工作区干净 + 收口提交**

```powershell
git status --porcelain
git add docs/reports/M0-report.md
git commit -m "docs(m0): finalize M0 report - acceptance checklist, measured numbers, real-sample roundtrip status"
git log --oneline
```

Expected: 提交前 porcelain 只含 M0-report.md（副本被 gitignore）；提交后 porcelain 为空；log 含 Task 1–9 全部提交。**不打包 exe、不发布、不触碰 rime_claude。**

---

## 自审记录（写计划时已执行）

1. **Spec 覆盖**：v2 §7 M0 六项 + 验收五条全部映射到 Task 1–9（对应关系见 Task 9 Step 4）；§4.2 闸门→Task 7；§4.3 映射→Task 6；§4.4 容错备份→Task 4；§8 搜索闸门→Task 5；§12 守则→Global Constraints 逐字。M1–M7 不在本计划范围（另出计划）。
2. **占位符扫描**：无 TBD/TODO/「类似 Task N」；所有代码步骤含完整代码；Task 8 盘点表的「实读填写」是调研任务的执行产物（命令与判定标准已给全），非计划占位符；M0-report 的「（实测）」字段均指明抄录来源命令。
3. **类型一致性**：FluxingPhrase{text,category}、Library 成员签名、SearchPhrases 返回 `std::vector<const Phrase*>`、ImportReport 四计数字段、ImportFluxing/ExportFluxing 签名在 Task 2/4/5/6/7/9 间逐一核对一致；GUID 三处（sln/两 vcxproj/ProjectReference）一致。

## 执行方式（保存后二选一）

1. **子代理驱动（推荐）**：superpowers:subagent-driven-development——每任务派新子代理执行，任务间两阶段审查。
2. **本会话执行**：superpowers:executing-plans——本会话按批执行，检查点审查。
