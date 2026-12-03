**M2 test/test_converter.cpp:123 变异态越界读** — ADDRESSED。
- 盘上回读 test/test_converter.cpp:123 = `CHECK(lib.phrases.size() == (size_t)2 && lib.phrases[0].category_id != lib.phrases[1].category_id);`；diff 该文件仅 1 行改动（review-9ff625d..aa9bd26.diff:63-64），夹具 :113-122 与 :124 逐字未动（盘上比对一致）。
- 短路语义坐实：test/harness.h:42-45 `CHECK(expr)` = `if (!(expr)) ReportFailure(__FILE__, __LINE__, #expr)`，常规布尔求值 ⇒ size≠2 时右侧 `phrases[1]` 永不求值，变异态 UB 消除；size=2 时守卫恒真，断言语义与原行逐字等价。
- 判别力复跑证据 build/taskfix-mutant-red.log:19-23：FAIL 确定性落 :119/:120/:122/:123，:22 打印守卫后完整表达式，:23 `(4 checks)`（历史 O2 为 3），:91 `== 39 tests, 1 failed ==`、:92 `EXITCODE=1`，进程正常汇总退出、无崩溃。
- 红判形态与产品代码自洽：src/phrase-core/src/Converter.cpp:14-24 先建分类、后全库扫描去重 ⇒ content-only 变异下 categories_created=2 仍成立（:121 不红），imported/skipped/size 三红 + 守卫第四红，与 log 完全吻合。

**M7 docs/reports/M0-report.md:6 转引不精确** — ADDRESSED。
- 盘上回读 docs/reports/M0-report.md:6 现为 `task-1-report.md:106`（仅删 `11/` 3 字符，行内其余逐字不动；diff:36-37）。
- 引用目标回读 .superpowers/sdd/plan-m0-phrase-core-2026-12-03/task-1-report.md:106 含「VS2022 BuildTools（17.14，MSVC 14.44.35207）」；:11 为 VS2026 18.7.11919.86 检测行、不含 17.14 ⇒ 新引用精确，缺陷不再存在。

**M8 .gitignore 末尾无换行** — ADDRESSED。
- 字节回读 .gitignore len=85（84+1）、tail=10（LF）、CR=0、BOM=False；diff 中 `\ No newline at end of file` 标记消除（diff:23-25），末行 pattern `test/fixtures/real-phrases-sample.yaml` 内容不变。

### 已跑核查（覆盖契约 / 字节口径 / 还原）
- 三步契约 log 全文回读（非抽查）：build/taskfix-green.log:87 `== 39 tests, 0 failed ==`、:88 `EXITCODE=0`，perf :73-74 = 0.811/0.654 ms（≤50 ms 闸门），:85 `TOLERANCE_VERDICT: SUPERSET_NOT_TOLERATED`；build/taskfix-restore-green.log:87-88 同形态 39/0、EXITCODE=0，perf :73-74 = 0.766/0.636 ms。红跑 EXITCODE=1 为 §10.2 预期判别力证明（控制器裁决在案）；最终提交态两绿跑均 0，符合「退出码必须为 0」约束口径。
- 还原独立坐实：src/phrase-core/src/Converter.cpp:24 盘上 = 原条件 `if (p.category_id == cat_id && p.content == s.text) {`，不依赖报告「src diff: EMPTY」自述；mutant log:2 仅 Converter.cpp 重编译，与单行变异施加/还原一致。
- 字节口径表复核（独立盘上测量）：test_converter.cpp 6201/BOM=True/CR=0/tail=10（=6166+35，恰为守卫文本字节数）；M0-report.md 11698/BOM=False/CR=0/tail=10（=11701−3）；.gitignore 85/tail=10 —— 三项均与 fix report §2 表一致。
- 三 log 全文无 warning 行（编译警告 0 声明成立）；点名测试 converter_import_same_text_two_categories、search_perf_5000_within_50ms、tolerance_gate_superset_g1_to_g8、converter_export_order_discriminating 均在 log 中且绿（红跑中仅靶测试红）。
- diff 包核对：3 files changed, 3 insertions(+), 3 deletions(-)，无授权外文件改动；按任务指示未重跑 git 命令，提交身份（aa9bd26，parent 9ff625d）取自控制器提供的 diff 包。

### New Breakage in the Fix Diff
None。守卫在正确态恒真、断言语义不变；size=0/1 短路、size>2 时 [0]/[1] 仍在界内，无新越界路径；`(size_t)2` 与 :122 既有风格一致；FAIL 打印文本变长仅为显示层变化（harness.h:44 #expr 字符串化）。M7 纯 3 字符引用修正、M8 纯 1 字节 LF 追加（gitignore 语义不变），均无副作用。

### Out-of-Scope Observations
None。

### Verdict
**Fix round:** All findings addressed, no new Critical/Important breakage.
