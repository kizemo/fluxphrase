# FluxPhrase M0 phrase-core 整分支终审报告

- 审查角色: Verifier（独立整分支终审，非单任务审查；全程只读，不改工作树/index/HEAD/分支状态）
- 分支: m0-phrase-core
- MERGE_BASE: 空树 4b825dc642cb6eb9a060e54bf8d69288fbee4904（unborn 起步无 main，取此覆盖 Task 1）
- HEAD: 9ff625d07c51100ed1bd7ee76f453637e3ffb85f
- 提交数: 12（7bb0e8f init docs → 806af15 skeleton → 02d9b7a codec → 7a64246 .gitkeep → d91969c 格式说明 → b8aa2b7 model → d6049c1 search → 0b16f04 converter → a089760 tolerance gate → 2897a52 O1–O6 → 0af729a 盘点 → 9ff625d M0 报告终版）
- diff 规模: 126 files / 16094 insertions（full --stat 含 thirdparty；-U10 diff 排除 vendored yaml-cpp 92 文件，Task 1 已字节验证，中性披露）
- 审查日期: 2026-12-03
- 报告落盘: .superpowers/sdd/plan-m0-phrase-core-2026-12-03/final-review-report.md（唯一可写交付）
- 裁决: VERDICT: PASS ｜ Ready to merge? YES

## Checks Performed（本轮实际核验，诚实区分已验证 vs 报告佐证）

1. git 只读核验（本轮）: HEAD=9ff625d07c51100ed1bd7ee76f453637e3ffb85f、branch=m0-phrase-core、rev-list --count=12、12 subjects 与审查包一致、status --porcelain -uall 仅 ?? 用户原稿「FluxPhrase-Development-Plan.md」（控制器裁决有意不入库）、diff --stat 尾行 126/16094、rime_claude HEAD=70402853d25c11a5176ba83ce887cb763daa3426 未动。
2. 本轮全文回读: src/phrase-core/src/FluxingCodec.cpp(137 行)、rime_claude/WeaselServer/PhrasesDialogIPC.cpp:350-488、docs/reports/M0-report.md(100 行)、progress.md:89-99 + Deferred/Parked rollup:98-99。
3. codec↔rime 逐字兼容全文对照（本轮 read-through）: FluxingCodec.cpp:10-135 ↔ PhrasesDialogIPC.cpp:361-486，YamlTrim/YamlUnquote/Load/Save 函数体逐字一致，仅授权改名（PhrasesDialogIPC::LoadPhrasesFromYaml→LoadFluxingYaml、SavePhrasesToYaml→SaveFluxingYaml、PipePhrase→FluxingPhrase）+ brief 规定的签名续行对齐空白；quirk 逐项保留（兜底 cur.text=trimmedFull :94↔src:445、inPhrase 永不重置、while(pos<=size)+break、BOM strip :39-42、单对剥引号 :19-27、保存不转义、binary|trunc、close→good :133-134↔src:484-485）。Task 2 审查程序化 124/126 精确（progress.md:28）佐证。
4. 定点 grep 回读（本轮）: Model.cpp:60 return phrases.back() / :107 return categories.back() / :172 return f.good()；FluxingCodec.cpp:134 return f.good()；test_converter.cpp:123 phrases[1] 越界行；test_model.cpp:76 roundtrip 仅 create_time（.code/update_time 在 :71-77 零命中）；test_tolerance_gate.cpp:81 注释过宽；fmt:54 收窄/:61 定案标题/:63 本体旧措辞。
5. 后台 bash 输出（本轮读取）: thirdparty_files=92、唯一子目录 yaml-cpp、.gitignore 84B tail=108('l') ⇒ 末尾无换行坐实。
6. vcxproj grep（本轮）: 两工程 PlatformToolset=v143(Debug+Release)、RuntimeLibrary=MultiThreadedDebug(Debug)/MultiThreaded(Release) ⇒ /MTd //MT 静态链接，零第三方运行时闸门配置成立。
7. 证据日志回读（本轮）: build/task9-step3-real-sample.log(87 行全文，:15-16 [SKIP] real-phrases-sample.yaml absent、:72-73 search_all_ms=0.860 hits=5000 / search_selective_ms=0.697 hits=1、:84 TOLERANCE_VERDICT: SUPERSET_NOT_TOLERATED、:86 == 39 tests, 0 failed ==、:87 EXITCODE=0)；task9-step1-green.log(:72-73=1.387/0.726、:86-87 39/0 EXITCODE=0)；task7 变异 log 系列经 M0-report §5/§5.1 转引（Task 9 审查确认 15 个 task7-*.log 在盘）。
8. 未重跑全套测试（披露明示禁止）；无具体疑点需聚焦重跑 ⇒ 绿/红证据依赖在盘 log（已读核验），非我重新执行。见 ⚠️W2。

## Strengths

- M0 生效硬闸门盘上全验证: 搜索 0.860/0.697 ms ≤ 50 ms @ 5,000 条（≈58× 裕度，task9-step3 log:72-73）；零第三方运行时（/MT+/MTd 静态、v143，vcxproj grep）；39/0 EXITCODE=0 两次相互佐证（step1+step3 log:86-87）。
- quirk 逐字兼容移植: 本轮全文对照确认 FluxingCodec 函数体与 rime 源逐字一致（仅授权改名），fallback/inPhrase/BOM/单对剥引号/不转义/close→good 等 quirk 全保留；容忍度 SUPERSET_NOT_TOLERATED 由 G1–G8 好/坏样本实证闸门锁定（test_tolerance_gate.cpp:101-104），非仅静态推断。
- 判别力证明有牙: BOM 变异 35/3 red（M0-report §5）；O1 四步证明（sort-only 变异体旧夹具存活 35/0 → 强化夹具 → 判红 35/1 FAIL test_search.cpp:64 ×2 → 还原复绿）；O2/O3×4/O4/O6 各变异体判红 39/1–2；损坏文件负对照 backup+false（Model.cpp:224 catch→BackupCorruptFile）。坏样本判红实证，非绿套件橡皮图章。
- 携带义务 O1–O8 全兑现并盘上验证: O1 swap+<utility> 恰 2 行（test_search.cpp:57/:6）；O2/O3 判别夹具（test_converter.cpp:113-124/:126-154）；O4 category-only（test_fluxing_codec.cpp:135-148 行使 :122-124 断言 text:""）；O6 guard save→load 前提（test_search_guard.cpp）；O7a/O7b/O8 恰 3 文档修复（fmt:54/:61、inv:49）。
- 诚实报告: 真实样本 ABSENT⇒[SKIP] 不伪造（log:15-16，M0-report §6）；35→39 计数差异裁决以实际末行为准不改测试凑数（M0-report:11）；M0-report:6 转引自标「本任务未回读」； mojibake（ACP=936）如实披露。
- 只读纪律: rime_claude HEAD 70402853 未动；真实 phrases.yaml 从未复制/写回（ABSENT）；status clean 仅用户原稿 untracked（有意不入库）。
- 分支卫生: 12 commits 每任务独立、message 逐字、author kizemo 一致；126 files/16094 insertions；.gitignore 排除 fixtures _tmp_* 与 real-phrases-sample.yaml。
- plan-mandated 逐字纪律: 即便保留已知 minor 缺口也无顺手修，缺口全部入台账而非静默修复或隐藏（Model.cpp:172 flush、roundtrip 断言、G7 注释等）。

## Issues

### Critical（0）

无。

### Important（0 开放；2 历史项已闭合）

- 历史 Task 5 Important（plan-mandated tie 夹具判别力缺口）→ 经 O1 闭合（四步证明 + swap 恰 2 行，M0-report §5.1 O1，本轮 test_search.cpp:57/:6  grep 佐证）。
- 历史 Task 2 Important（净克隆复现性: test/fixtures 零跟踪无代码建目录 ⇒ 干净检出 9/11 codec 红，progress.md:29）→ 经控制器批准微任务选项 a 闭合（commit 7a64246 跟踪 test/fixtures/.gitkeep，净克隆 bad/green 双跑验收）。
- 本轮无新增 Important。

### Minor（8 开放，均可延迟；逐条 file:line + 触发/影响/证据/延迟理由）

M1. src/phrase-core/src/Model.cpp:172 — SaveLibrary `return f.good()` 在 ofstream 析构 flush/close 之前求值。
- 触发: flush 期失败（如磁盘满/IO 错误）时 good() 已求值返回 true，析构 flush 失败被漏检。
- 影响: library.yaml 保存可能在实际未落盘时报成功（静默数据丢失隐患）。M0 为纯库+文档、无 GUI/用户持久化路径行使，故 M0 范围内影响有限。
- 证据: 本轮 grep Model.cpp:172 return f.good()（无 close）；对比 FluxingCodec.cpp:133-134 close→good（rime-faithful，src:484-485）形成不对称；brief:413-418 / plan:1491 逐字锁定，no-顺手修规则正确保留（progress.md:57）。
- 延迟理由: plan-mandated 逐字，修复须计划偏离授权；M0 库 scope 未行使持久化。**最高优先延迟项**，建议 M1 显式 f.flush()+f.close() 后 good()（镜像 codec/rime）+ 磁盘满回归测试。非合并阻塞。

M2. test/test_converter.cpp:123 — `CHECK(lib.phrases[0].category_id != lib.phrases[1].category_id);` 变异态越界读。
- 触发: 故意施加 content-only 去重变异体（Converter.cpp:24 删 category_id 条件）⇒ 同文异类导入 size=1，:122 CHECK_EQ(size,2) 非致命判红后 :123 读 phrases[1] 越界 = 真 UB。
- 影响: 仅测试代码、仅故意变异态触发；正确实现 size 恒 2 无 UB；红判由 :119/120/122 三 CHECK 确定性成立（O2 red log 39/1，未崩溃，M0-report §5.1 O2）。
- 证据: 本轮 grep test_converter.cpp:123 精确行；M0-report §5.1 O2 FAIL :119/120/122 (3 checks)；progress.md:84 rollup 明示「终审修复波候选」。
- 延迟理由: test-only、变异态专属、不影响产品代码/绿跑/已成立的变异证明。建议可选修复波加 1 行短路守卫 `lib.phrases.size()==2 &&`。非合并阻塞。

M3. test/test_model.cpp:71-77 — roundtrip 循环断言 id/content/category_id/sort/create_time，未断言 code/update_time 持久化。
- 触发: code/update_time 字段往返未被断言覆盖。
- 影响: 覆盖缺口（非产品缺陷）；字段实现可见读写（Model.cpp save/load），仅缺断言。
- 证据: 本轮 grep test_model.cpp:76 仅 create_time；.code/update_time 在 :71-77 零命中（:22 update_time 属另一用例）；brief:102-108 逐字锁定（progress.md:58）。
- 延迟理由: brief-locked 覆盖缺口，非阻塞。建议下波 +2 CHECK_EQ（code/update_time）。

M4. src/phrase-core/src/Model.cpp:60 / :107 — AddPhrase `return phrases.back();` / AddCategory `return categories.back();` 返回 vector 元素引用。
- 触发: 调用方持有引用跨后续 push（vector realloc）⇒ 悬空引用。
- 影响: 未来 M1 UI 代码若持引用跨添加就 UB；M0 测试均按值读 .id 规避（Task 4 悬空修复波已转换测试站点）。
- 证据: 本轮 grep Model.cpp:60/:107 return .back()；plan-mandated API 形状。
- 延迟理由: 设计级、plan-mandated、M0 测试已规避。建议 M1 改返回 id(int64_t) 或文档化引用失效。非合并阻塞。

M5. test/test_tolerance_gate.cpp:81 — G7 注释「引号内首尾空白保留 + 内嵌引号稳定往返」过宽。
- 触发: 夹具 :82-87 只断言空白「 你好 」，未断言内嵌引号；注释声称超出夹具实证。
- 影响: 测试内部注释 over-claim；用户 facing doc 侧已修（fmt:54 O7a 收窄「内嵌引号…源码行为，闸门夹具未断言」）；内嵌引号行为另由 codec_embedded_quotes_roundtrip（test_fluxing_codec.cpp:95-105）覆盖。
- 证据: 本轮 grep test_tolerance_gate.cpp:81 注释原文 + fmt:54 收窄文本；brief 逐字锁定注释（progress.md:84，M0-report §5.2 O7a「:81 闸门注释为 brief 逐字锁定，不动」）。
- 延迟理由: doc 侧已闭合，残余为 brief-locked 测试注释，行为另有覆盖。建议授权测试文本波收窄注释。非阻塞。

M6. docs/phrases-yaml-format-guide.md:63 — §7 本体「大概率不容忍（v2 §4.2 静态推断）」旧措辞与 :61 定案标题并存。
- 触发: :61 标题已「已由 Task 7 闸门实证定案」（O7b），:63 本体仍 hedge「静态推断」。
- 影响: 标题定案/本体 hedge 轻微不一致；定案 verdict 已录于标题 + docs/storage-design-decision.md + M0-report §4，本体 hedge 陈旧但非假（静态推断确为原依据，现已实证）。
- 证据: 本轮 grep fmt:61/:63 原文；O7b 裁决明示本体不动（控制器范围，progress.md:93）。
- 延迟理由: 控制器范围 doc nit，O7b 有意留本体。建议未来授权措辞波 1 行对齐。非阻塞。

M7. docs/reports/M0-report.md:6 — 转引「task-1-report.md:11/106」不精确。
- 触发: 17.14 产品版本号仅在 task-1-report.md:106；:11 为 VS2026 18.7 检测行。
- 影响: 琐碎引用不精确；M0-report:6 自标「本任务未回读」诚实披露转引性质。
- 证据: 本轮 M0-report:6 全文回读 + progress.md:96 prep-minor + Task 9 审查抽查 task-1-report.md:106 坐实「VS2022 BuildTools（17.14，MSVC 14.44.35207）」。
- 延迟理由: trivial doc nit。建议可选 1 token 修「:11/106」→「:106」。非阻塞。

M8. .gitignore:6（EOF）— 末尾无换行。
- 触发: 文件 84B，尾字节=108('l'，real-phrases-sample.yaml 末字符)，无 trailing LF。
- 影响: cosmetic；git 正常处理；审查包 :157 标 `\ No newline at end of file`。docs LF/末尾 LF 惯例不适用于 .gitignore（非 doc）。
- 证据: 本轮 bash gitignore_bytes=84 tail=108。
- 延迟理由: 纯 cosmetic。建议可选补 1 字节换行。非阻塞。

## Deferred / Parked 逐条 Triage（progress.md:98-99 rollup 全清单，18 条）

裁决总则: 必须合并前修 = 0；所有开放项均 Minor / plan-mandated / test-only / doc-nit，各有可接受延迟理由。CLOSED = 携带义务已兑现并盘上验证；DEFER = 可接受延迟（附理由）。

- T1 Task1 minor① yaml-cpp 6 条 /W4 警告（C4244×5、C4702×1）→ DEFER。plan-inherent 噪声（Level4+verbatim 双约束），vendored 冻结禁改；静音须修订计划。非缺陷。证据 progress.md:21/:35，Task1 审查警告位置定点吻合。
- T2 Task1 minor② 冒烟判别力有限（fixture_root 仅非空、roundtrip 未对照预期字节）→ CLOSED。Task6/7 真实夹具补足: codec_roundtrip_bytes_exact 字节级 BOM+CRLF（test_fluxing_codec.cpp:26-42）、G1–G8、O1–O6 判别夹具。证据 progress.md:21 + M0-report §5/§5.1。
- T3 Task2 minor category-only save 分支未行使 → CLOSED。O4: test_fluxing_codec.cpp:135-148 行使 FluxingCodec.cpp:122-124 断言 text:""；mutant 删 :124 ⇒ 39/2 red（task7-o4-mutation-red.log）。证据 M0-report §5.1 O4 + progress.md:30。
- T4 Task2 parked BAD 崩溃形态（CHECK 非致命+无守卫 back[0] ⇒ 目录缺失类失败表现为进程崩溃非逐用例红）→ DEFER。test-harness 人机工程，brief 逐字既有行为；非产品缺陷；失败可读化属新任务范围（计划未 mandate）。M0 闸门证据不受影响（绿跑+变异红均带 EXITCODE 入 log）。证据 progress.md:38。留未来 harness 任务。
- T5 Task3 minor 前向「实证/已锁定」措辞（fmt:6-7/:44 引用 Task7 产物）→ CLOSED。Task7 闸门落盘 test_tolerance_gate.cpp G1–G8，verdict SUPERSET_NOT_TOLERATED 与静态推断一致 ⇒ O5 裁决保留 fmt:6-7/:44 原文（现有实证背书）。证据 progress.md:47 + M0-report §5.1 O5。
- T6 Task4 minor① SaveLibrary flush 时机 → DEFER→M1（= Issue M1）。plan-locked verbatim（brief:413-418）；M0 纯库无用户持久化路径；最高优先 M1 硬化（显式 flush+close+回归测试）。证据 progress.md:57 + 本轮 Model.cpp:172 grep。
- T7 Task4 minor② roundtrip 缺 code/update_time 断言 → DEFER（= Issue M3）。brief-locked（brief:102-108）；字段可见持久化；下波 +2 CHECK_EQ。证据 progress.md:58 + 本轮 test_model.cpp:76 grep。
- T8 Task5 Important tie 夹具判别力缺口 → CLOSED。O1 四步证明: sort-only 变异体旧夹具存活 35/0 → swap+<utility> 恰 2 行强化 → 判红 35/1 FAIL test_search.cpp:64 ×2 → 还原复绿 35/0。证据 M0-report §5.1 O1 + 本轮 test_search.cpp:57/:6 grep 佐证 + progress.md:68。
- T9 Task5 minor① EXITCODE 入日志流程改进 → CLOSED。自 Task6 执行；task9-step1/step3 log:87 EXITCODE=0 在盘。证据 progress.md:68 + 本轮 log 回读。
- T10 Task5 minor② loaded id-0 guard 夹具变体 → CLOSED。O6: test_search_guard.cpp 新独立文件（保 O1 恰 2 行授权不污染），手工 id-0 分类+AddPhrase→SaveLibrary→LoadLibrary→FindCategory(0)!=nullptr→SearchPhrases 必须空；mutant 删 Search.cpp:22 guard ⇒ 39/1 FAIL :25。证据 M0-report §5.1 O6 + progress.md:68。
- T11 Task6 minor×2 去重键+导出序判别夹具 → CLOSED。O2: test_converter.cpp:113-124（同文异类非重复），mutant Converter.cpp:24 删 category_id ⇒ 39/1 FAIL :119/120/122；O3: :126-154 逐位序敏感，四变异体（cat-id-only/cat-name-only/phrase-id-only/phrase-content-only）各 39/1 只命中新夹具。证据 M0-report §5.1 O2/O3 + progress.md:77。
- T12 Task7 minor① O2 夹具 :123 变异态 UB → DEFER（= Issue M2）。test-only、仅故意变异触发、正确实现 size=2、红判由 :119/120/122 确定性成立（O2 red log 39/1 未崩溃）。rollup 指定修复波候选，非合并阻塞；建议 1 行短路守卫。证据 progress.md:84 + 本轮 test_converter.cpp:123 grep。
- T13 Task7 minor② G7 内嵌引号声称过宽 → PARTIAL CLOSED + DEFER 残余（= Issue M5）。doc 侧 O7a 已修（fmt:54 收窄）；闸门注释 test_tolerance_gate.cpp:81 brief-locked 不动；内嵌引号行为另由 codec_embedded_quotes_roundtrip（test_fluxing_codec.cpp:95-105）覆盖。残余测试注释留授权波。证据 progress.md:84 + M0-report §5.2 O7a + 本轮 grep。
- T14 Task7 minor③ §7:61 标题陈旧 → CLOSED。O7b: fmt:61 改「超集存储推断（静态；已由 Task 7 闸门实证定案，见 docs/storage-design-decision.md）」。证据 M0-report §5.2 O7b + 本轮 fmt:61 grep。
- T15 Task7 minor④ line30 Task2 mutant 存活声称被 O4 supersede → CLOSED。O4 实证（删 :124 判红）取代旧「mutant 全存活」声称；订正见 Task7 complete 行。证据 progress.md:84 + M0-report §5.1 O4。
- T16 Task8 minor 安装器默认写值未读 → CLOSED。O8: docs/extraction-boundary-audit.md:49 纯插入「（推断：安装器默认写入值未读）」，既有括号不改；只标记不读安装器代码。证据 M0-report §5.2 O8 + progress.md:89。
- T17 Task9 minor fmt:63 本体旧措辞 → DEFER（= Issue M6）。控制器范围（O7b 裁决本体不动）；定案已录于标题+定案.md+M0-report §4；本体 hedge 陈旧非假。建议未来授权措辞波。证据 progress.md:93 + 本轮 fmt:63 grep。
- T18 Final-review prep minor M0-report:6 转引「:11/106」不精确 → DEFER（= Issue M7）。trivial，17.14 仅 :106（:11=VS2026 18.7），自标「未回读」。建议可选 :11/106→:106。证据 progress.md:96 + 本轮 M0-report:6 回读。

携带义务 O1–O8 处置: 全兑现（O1→T8、O2/O3→T11、O4→T3、O5→T5、O6→T10、O7a→T13、O7b→T14、O8→T16），盘上验证见 M0-report §5.1/§5.2 + 本轮 grep/全文回读。

## ⚠️ 无法盘上验证项（显式边界，非产品缺口）

- ⚠️W1 真实 phrases.yaml 往返: 源 %APPDATA%\Fluxing\phrases.yaml ABSENT（Test-Path=False），converter_real_sample_roundtrip_or_skip = [SKIP]（task9-step3 log:15-16）。无法盘上验证真实文件兼容性；验收③以「诚实记录不存在」分支成立（plan/控制器裁决④明定）。待用户机器有真实文件后只读复制至 test/fixtures/real-phrases-sample.yaml（.gitignore:6 排除入库）重跑补验（test_converter.cpp:99-111 自动 SKIP→真实往返）。
- ⚠️W2 全套测试未由我重跑: 披露明示禁止重跑全套；无具体疑点需聚焦重跑。39/0 + EXITCODE=0 + perf + verdict + [SKIP] 依赖在盘 log（本轮已读核验内容），非我重新执行构建/测试。绿/红判别力证据为 Task7/9 运行产物（15 个 task7-*.log + task9 两 log，Task9 审查确认在盘）。
- ⚠️W3 thirdparty 92/92 字节全量重验未由我重跑: 本轮仅核计数=92 + 唯一子目录 yaml-cpp（bash）。Task1 审查程序化 504,437B diff（LF 归一，CONTENT/TRAILING-NL/MISSING/EXTRA 全 0，progress.md:20）为佐证；我未独立重跑全量字节比对。
- ⚠️W4 perf/工具链数字为运行特定值: 0.860/0.697 ms 从 task9-step3 log:72-73 读取，非我重测（≤50 达标，≈58× 裕度，Step1 1.387/0.726 亦达标佐证）。v143+/MT 配置本轮 vcxproj grep 盘上验证；实际编译器解析（VS2026 18.7 + 并排 VS2022 BuildTools 17.14 提供 v143/MSVC 14.44.35207）由 Task1/9 report+log 佐证，我未重跑 vswhere/build。

注: codec↔rime 逐字兼容本轮已全文 read-through 对照一致（Checks #3），不列 ⚠️；Task2 程序化 124/126 佐证。

## Recommendations

立即合并（Ready: YES）。以下均非合并阻塞。

可选一波修复（FIX_BASE=9ff625d，按控制器授权挑选，均最小可逆）:
1. test_converter.cpp:123 加短路守卫 `lib.phrases.size()==2 &&`（1 行，test-only，消除变异态潜在 UB）— rollup 指定候选（T12/M2）。
2. fmt:63 本体措辞对齐定案 verdict（1 行，doc；需控制器授权，因 O7b 明示本体不动）（T17/M6）。
3. M0-report:6 转引「:11/106」→「:106」（1 token，doc）（T18/M7）。
4. .gitignore 末尾补换行（1 字节，cosmetic）（M8）。

M1 backlog（需计划修订/偏离授权，非本分支）:
- Model.cpp SaveLibrary 显式 f.flush()+f.close() 后 return f.good()（镜像 FluxingCodec/rime close→good 模式）+ 磁盘满/IO 错误回归测试。**最高优先**（T6/M1）。
- test_model.cpp roundtrip +2 CHECK_EQ（code/update_time）（T7/M3）。
- AddPhrase/AddCategory 改返回 id(int64_t) 或文档化引用失效（T?/M4）。
- test_tolerance_gate.cpp:81 注释收窄至夹具实证范围（brief 偏离授权）（T13/M5）。
- Converter 导出 O(n²) 去重 → unordered_set（若规模增长；非 M0 闸门，搜索 perf 已达标）。
- test harness 失败形态可读化（BAD 崩溃 → 逐用例红；Task2 parked，T4）。

开放验证项跟踪:
- 真实样本补验（⚠️W1）: 用户机器有真实 phrases.yaml 时只读副本进 test/fixtures/real-phrases-sample.yaml（gitignored），重跑 tools\build-and-test.ps1，[SKIP]→真实往返断言。

纪律提醒:
- 禁改 vendored yaml-cpp（6 警告 plan-inherent，静音须修订计划，T1）。
- rime_claude 工作树脏（` M librime`、`?? True`、`?? WeaselDeployer.rc/WeaselServer.rc/WeaselSetup.rc`）为外部/既有状态，HEAD 70402853 未动，台账 attest 本项目零写入 ⇒ 非本分支缺陷，无需动作（观察项）。

## Assessment

M0 验收五条（v2:228 / M0-report §7 五勾）逐项:
- [x] ① phrase-core 独立编译通过（R9）— Steps1/3 构建 phrase-core.lib + phrase-core-tests.exe 成功，EXITCODE=0（log:87）。
- [x] ② 格式说明文档落盘 — docs/phrases-yaml-format-guide.md 68 行，O7a/O7b 措辞收口（fmt:54/:61）。
- [x] ③ 真实 phrases.yaml 副本往返或诚实记录不存在 — 源 ABSENT⇒[SKIP] 诚实分支（log:15-16，M0-report §6），⚠️W1 待补验。
- [x] ④ 负对照判别力证明 — 损坏文件 backup+false（Model.cpp:224）+ BOM 变异 35/3 red + O1–O6 各变异体判红（M0-report §5/§5.1）。
- [x] ⑤ 存储方案定案 — SUPERSET_NOT_TOLERATED（log:84），docs/storage-design-decision.md。

硬闸门（M0 生效）:
- 搜索 ≤50 ms @ 5,000 条: ✓ 0.860/0.697 ms（≈58× 裕度，log:72-73）。
- 零第三方运行时（/MT 静态链接）: ✓ vcxproj v143 + MultiThreaded/MTd（本轮 grep）。
- 其余 v2 §8 预算（常驻工作集/分发包体积/热键延迟/长稳等）属 M5/M6 实测范围，不在 M0 覆盖（M0-report §8 范围说明）。

分支卫生: 12 commits、HEAD 9ff625d、status clean（仅用户原稿 untracked 有意不入库）、rime_claude HEAD 70402853 未动、126 files/16094 insertions、每任务独立提交 message 逐字 author kizemo。

开放项汇总: Critical 0 / Important 0（2 历史项已闭合）/ Minor 8（M1–M8，均 plan-mandated 或 test-only/doc-nit，逐条延迟理由见 Triage T1–T18）。携带义务 O1–O8 全兑现并盘上验证。

⚠️ 边界: W1 真实样本不可验（ABSENT 诚实分支）/ W2 全套未由我重跑（披露禁止，log 已读核验）/ W3 thirdparty 全量字节未重验（计数=92 已核）/ W4 perf/工具链运行特定值（log 读取非重测）。

VERDICT: PASS

Ready to merge? YES — M0 生效闸门盘上全验证（搜索 ≤50ms@5000 + 零第三方运行时 + 39/0 EXITCODE=0 + SUPERSET_NOT_TOLERATED + 判别力证明），无 Critical/Important 开放项，8 Minor 均 plan-mandated 或 test-only/doc-nit 且各有可接受延迟理由；可选修复波（4 候选）与 M1 backlog 已列，均非合并阻塞。真实样本往返为计划明定诚实 [SKIP] 分支，待真实文件后补验，不阻塞 M0 合并。
