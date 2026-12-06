# M0 测试报告（终版，Task 9 收口）

## 1. 运行环境
- 构建：Release|x64，MSVC v143，/MT 静态链接（本任务回读：两 vcxproj PlatformToolset=v143，Release RuntimeLibrary=MultiThreaded）
- 命令：`pwsh -NoProfile -File tools\build-and-test.ps1`
- VS 路径：`C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools`（本任务 vswhere 回读 installationVersion=18.7.11919.86；MSBuild 自动从并排 VS2022 BuildTools 解析 v143，其 MSVC 14.44.35207 目录本任务实测在盘；「VS2022 BuildTools 17.14」产品版本号抄 task-1-report.md:106，本任务未回读）

## 2. 测试计数（抄最终运行末行 `== N tests, M failed ==`）
- N = 39，M = 0（实测末行 `== 39 tests, 0 failed ==`，build/task9-step3-real-sample.log:86，EXITCODE=0 见 :87）
- Step 1 首跑亦 39/0（build/task9-step1-green.log:86-87），两次运行相互佐证。
- 注：brief Step 1 预期 `== 35 tests, 0 failed ==` 为旧值（携带义务夹具加入前）；控制器裁决①以实际运行末行为准，不改测试凑数。

## 3. 性能闸门（抄 search_perf 测试输出两行）
- search_all_ms = 0.860（hits=5000，实测，≤50 达标）
- search_selective_ms = 0.697（hits=1，实测，≤50 达标）
- 出处：build/task9-step3-real-sample.log:72-73（Task 9 Step 3 最终运行；性能数字随运行波动，以本次为准）
- Step 1 首跑 1.387 / 0.726（build/task9-step1-green.log:72-73），亦达标。
- 范围：本项对应 v2 §8「搜索过滤响应 ≤ 50 ms @ 5,000 条短语」（基准夹具），是 M0 唯一可提前验证的资源/性能指标；其余 §8 指标为 M5 实测范围（见 §8）。

## 4. 容忍度闸门（抄输出原文）
- TOLERANCE_VERDICT: SUPERSET_NOT_TOLERATED（build/task9-step3-real-sample.log:84；Step 1 :84 同）
- 定案：docs/storage-design-decision.md

## 5. 判别力证明（抄变异测试输出）
- 变异内容：`src/phrase-core/src/FluxingCodec.cpp:106` BOM 行临时注释为 `// utf8 += "\xEF\xBB\xBF";  // UTF-8 BOM  [MUTATION-TEST temporary]`（git diff 恰 1 行）
- 变异后 FAIL 行（原文，build/task7-step3-mutation-red.log:19-20/79-81）：
  ```
  FAIL F:\soft\00selfmade\fluxphrase\test\test_fluxing_codec.cpp:33: testutil::ReadFileBytes(path) == expected
  [FAIL] codec_roundtrip_bytes_exact (1 checks)
  FAIL F:\soft\00selfmade\fluxphrase\test\test_tolerance_gate.cpp:95: testutil::ReadFileBytes(g8) == std::string("\xEF\xBB\xBF")
  [FAIL] tolerance_gate_superset_g1_to_g8 (1 checks)
  ```
  另判红 `codec_save_skips_both_empty`（test_fluxing_codec.cpp:121，BOM 缺失连带命中；该 FAIL 表达式含中文字面量，日志按 ACP=936 渲染为 mojibake，原文见 build/task7-step3-mutation-red.log:38）
- 变异后末行计数（原文）：`== 35 tests, 3 failed ==`，EXITCODE=1
- 还原后末行计数：== 35 tests, 0 failed ==（build/task7-step4-restored-green.log，EXITCODE=0）
- git diff FluxingCodec.cpp 为空：是（Step 4 运行后实测 `git diff -- src/phrase-core/src/FluxingCodec.cpp` 输出为空）
- 注：以上 BOM 变异证明运行于携带义务夹具加入之前（当时 N=35）；O1–O6 夹具加入后 N=39，见 §5.1。

### 5.1 携带义务 O1–O6 判别力证明（第二提交）
- 夹具加入后先跑绿：`== 39 tests, 0 failed ==`，EXITCODE=0（build/task7-o2346-fixtures-green.log）
- 方法：变异临时施加于 src → 判红构建 → edit 工具逆向精确替换逐字还原（不用 git checkout，避免 autocrlf smudge 破坏字节口径）。O2/O3/O4/O6 每次判红构建打印目标文件完整 git diff（只显示当前变异行 ⇒ 同时证明前序变异已还原）；最终 `git diff -- src/` 为空（task7-final-green.log 运行后实测）。各变异还原后不做中间绿构建（还原由 diff 空 + 最终绿证明）。

**O1 搜索 tie-break（sort 相等按 id）——四步证明**
- 夹具强化：test/test_search.cpp 恰 +2 行（`#include <utility>`；search_order_sort_then_id 内 `std::swap(lib.phrases[0], lib.phrases[2]);`），使 sort-only 实现不再与正确实现等价。
- Step1 sort-only 变异体（Search.cpp:32 `return a->id < b->id;` → `return false;`）在旧夹具下存活：`== 35 tests, 0 failed ==`，EXITCODE=0（build/task7-o1-step1-survival-green.log:79-80）
- Step2 强化夹具 + 正确实现：`== 35 tests, 0 failed ==`，EXITCODE=0（build/task7-o1-step2-strengthened-green.log:80-81）
- Step3 强化夹具 + sort-only 变异体判红：`== 35 tests, 1 failed ==`，EXITCODE=1；FAIL test_search.cpp:64 ×2、`[FAIL] search_order_sort_then_id (2 checks)`（build/task7-o1-step3-mutation-red.log:65-67/81-82）
- Step4 逐字还原复绿：`== 35 tests, 0 failed ==`，EXITCODE=0（build/task7-o1-step4-restored-green.log:79-80），Search.cpp diff 空

**O2 导入去重键 = content+category_id**
- 夹具：converter_import_same_text_two_categories（test_converter.cpp:113-124，同文异类不是重复）
- 变异：Converter.cpp:24 删 `p.category_id == cat_id &&` ⇒ `== 39 tests, 1 failed ==`，EXITCODE=1；FAIL test_converter.cpp:119/120/122、`[FAIL] converter_import_same_text_two_categories (3 checks)`（build/task7-o2-mutation-red.log）

**O3 导出序（分类间/类内 sort→id）——四个变异体**
- 夹具：converter_export_order_discriminating（test_converter.cpp:126-154；乙 id1 手工 sort2、甲 id2 手工 sort1；甲类内 丙 sort3/丁 sort1/戊 sort1，逐位序敏感断言 庚""/丁甲/戊甲/丙甲/己乙）
- cat-id-only（分类比较器删 sort 行）：`== 39 tests, 1 failed ==`，6 checks（build/task7-o3a-cat-id-only-red.log）
- cat-name-only（分类比较器改 name）：`== 39 tests, 1 failed ==`，6 checks（build/task7-o3b-cat-name-only-red.log）
- phrase-id-only（类内比较器删 sort 行）：`== 39 tests, 1 failed ==`，3 checks（build/task7-o3c-phrase-id-only-red.log）
- phrase-content-only（类内比较器改 content）：`== 39 tests, 1 failed ==`，2 checks（build/task7-o3d-phrase-content-only-red.log）
- 四个变异体均只命中新夹具（现有 converter 用例在各变异下仍绿，归因干净）；FAIL 表达式中文字面量按 ACP=936 渲染为 mojibake，测试名行与计数行为干净 ASCII，原文见各 log。

**O4 保存 category-only 分支必须输出 text: ""**
- 夹具：codec_save_category_only_emits_empty_text（test_fluxing_codec.cpp:135-149，字节级断言两行 + 回读）
- 变异：FluxingCodec.cpp:124 删 `appendLine(L"  text: \"" + p.text + L"\"");` 行 ⇒ `== 39 tests, 2 failed ==`，EXITCODE=1；新夹具 FAIL :142（1 checks）+ 连带 codec_roundtrip_bytes_exact FAIL :33/:37（2 checks）（build/task7-o4-mutation-red.log）

**O5 格式说明措辞裁决（不改文件）**
- 闸门实证 TOLERANCE_VERDICT: SUPERSET_NOT_TOLERATED 与静态推断一致 ⇒ docs/phrases-yaml-format-guide.md :6-7（行为已被表征测试锁定）与 :44（§5 标题「闸门夹具 G1–G8 实证」）措辞保留原文，before/after = 不变。
- §7 :61 标题「待 Task 7 闸门实证定案」按 progress.md:47 裁决明示不在本任务范围，不动（遗留：Task 9 收口时可更新）。**Task 9 收口已按 O7b 更新**（见 §5.2）。

**O6 搜索 guard 对 loaded id-0 分类行**
- 可行性坐实（盘上回读）：Model.cpp:143-150 SaveLibrary 全量写 categories 含 id-0；Model.cpp:190-199 LoadLibrary 不过滤 id-0 行。
- 夹具：test/test_search_guard.cpp（新独立文件，保持 O1 对 test_search.cpp「恰两行」授权不被污染）；手工 push id-0 分类「默认」+ AddPhrase(你好,0) → SaveLibrary → LoadLibrary → FindCategory(0)!=nullptr → SearchPhrases(loaded,默认,-1) 必须空。
- 变异：Search.cpp:22 删 `&& p.category_id != 0` ⇒ `== 39 tests, 1 failed ==`，EXITCODE=1；FAIL test_search_guard.cpp:25 `hits.empty()`、`[FAIL] search_guard_loaded_id0_category_row (1 checks)`（build/task7-o6-mutation-red.log）
- fresh 夹具下删 guard 行为等价（FindCategory(0)=nullptr），故必须走保存→加载——此即该夹具的判别力设计。

### 5.2 Task 9 收口文档动作（控制器裁决②，恰三处修复）
- O7a：docs/phrases-yaml-format-guide.md:54 G7 行中列收窄为「空白保留（Task 7 闸门夹具实证）；内嵌引号剥一对后稳定往返（源码行为，闸门夹具未断言）」——依据：test/test_tolerance_gate.cpp:82-87 夹具只断言空白「 你好 」，未断言内嵌引号；:81 闸门注释为 brief 逐字锁定，不动、不补内嵌引号断言。
- O7b：同文件 :61 §7 标题改为「超集存储推断（静态；已由 Task 7 闸门实证定案，见 docs/storage-design-decision.md）」，本体 :63 不动。
- O8：docs/extraction-boundary-audit.md:49 在「故默认安装即 %APPDATA%\Fluxing\phrases.yaml」后纯插入「（推断：安装器默认写入值未读）」，既有括号内容不改。
- 本任务无新代码/测试改动（裁决⑥），TDD Evidence = N/A；验证 = brief Steps 1–3 实际运行 + 文档字节级复验。

## 6. 真实样本往返（Task 9 填写）
- %APPDATA%\Fluxing\phrases.yaml 存在：**否**（Step 2 Test-Path=False，输出 `ABSENT: %APPDATA%\Fluxing\phrases.yaml 不存在，如实记录`；未复制、未写回源）
- 副本路径：test/fixtures/real-phrases-sample.yaml 未生成（源不存在）；夹具目录仅 .gitkeep 与自造 sample-phrases.yaml
- converter_real_sample_roundtrip_or_skip 结果：**[SKIP]**（build/task9-step3-real-sample.log:15-16，用例以 [ OK ] 正常退出）
- 如实记录：真实样本不存在，往返验证以自造样本代替（converter_roundtrip_multiset / converter_sample_fixture，test/test_converter.cpp:72-97）；待用户机器有真实文件后补验——只读复制真实 phrases.yaml 至 test/fixtures/real-phrases-sample.yaml（.gitignore:6 已排除入库），重跑 tools\build-and-test.ps1，该用例自动由 SKIP 转为真实往返断言（test/test_converter.cpp:99-111）。

## 7. 验收清单（对照 v2 §7 M0 验收，Task 9 逐项勾选）
- [x] phrase-core 独立编译通过（R9）——Task 9 Steps 1/3 构建 phrase-core.lib + phrase-core-tests.exe 成功，EXITCODE=0
- [x] 格式说明文档落盘（docs/phrases-yaml-format-guide.md）——已落盘，本任务完成 O7a/O7b 措辞收口
- [x] Fluxing 真实 phrases.yaml 副本导入导出往返无误（或如实记录不存在）——源 ABSENT，如实记录并以自造样本代替，见 §6
- [x] 负对照判别力证明（损坏文件判红 + BOM 变异判红）——见 §5/§5.1（Task 7 历史证据，引用的 15 个 task7-*.log 本任务回读确认在盘）
- [x] 存储方案定案（docs/storage-design-decision.md）——SUPERSET_NOT_TOLERATED，见 §4
- M0 六项工作（v2 §7）对应（brief Step 4）：项1→Task 2/3，项2→Task 8，项3→Task 1/2/4/5/6，项4→Task 7，项5→Task 2/4/6/7 测试，项6→Task 1。

## 8. 阻塞与待验证
- 无阻塞。Task 9 Steps 1–3 全部 EXITCODE=0（build/task9-step1-green.log:87、build/task9-step3-real-sample.log:87）。
- 待验证：真实样本往返——源文件 ABSENT，以自造样本代替，待用户机器有真实文件后补验（方式见 §6）。
- 收口动作：O7a/O7b/O8 三处文档修复已完成（见 §5.2）；格式说明 §7 标题措辞已按 O7b 更新，§5.1 O5「遗留」项关闭。
- 范围说明：v2 §8 资源与性能预算为「硬验收，M5 实测」；其中搜索过滤响应已在 M0 提前验证（§3），其余指标（常驻工作集、分发包体积、热键延迟、长稳等）属 M5/M6 实测范围，不在本报告覆盖。
