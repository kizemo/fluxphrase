# M0 测试报告（初版，Task 9 收口为终版）

## 1. 运行环境
- 构建：Release|x64，MSVC v143，/MT 静态链接
- 命令：`pwsh -NoProfile -File tools\build-and-test.ps1`
- VS 路径：`C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools`（VS2026 BuildTools 18.7.11919.86；MSBuild 自动从并排 VS2022 BuildTools 17.14 / MSVC 14.44.35207 解析 v143。抄 task-1-report.md:11/106）

## 2. 测试计数（抄最终运行末行 `== N tests, M failed ==`）
- N = 35，M = 0（实测末行 `== 35 tests, 0 failed ==`，build/task7-step4-restored-green.log，EXITCODE=0）

## 3. 性能闸门（抄 search_perf 测试输出两行）
- search_all_ms = 0.983（实测，≤50 达标）
- search_selective_ms = 0.825（实测，≤50 达标）
- 出处：build/task7-step4-restored-green.log（Step 4 还原后运行；性能数字随运行波动，收口时以最终运行为准）

## 4. 容忍度闸门（抄输出原文）
- TOLERANCE_VERDICT: SUPERSET_NOT_TOLERATED
- 定案：docs/存储方案定案.md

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

## 6. 真实样本往返（Task 9 填写）
- %APPDATA%\Fluxing\phrases.yaml 存在：（是/否）
- 副本路径：test/fixtures/real-phrases-sample.yaml（只读复制，不入库）
- converter_real_sample_roundtrip_or_skip 结果：（OK / SKIP）

## 7. 验收清单（对照 v2 §7 M0 验收，Task 9 逐项勾选）
- [ ] phrase-core 独立编译通过（R9）
- [ ] 格式说明文档落盘（docs/phrases-yaml-格式说明.md）
- [ ] Fluxing 真实 phrases.yaml 副本导入导出往返无误（或如实记录不存在）
- [ ] 负对照判别力证明（损坏文件判红 + BOM 变异判红）
- [ ] 存储方案定案（docs/存储方案定案.md）

## 8. 阻塞与待验证
- 无阻塞。§6/§7 为 Task 9 占位；携带义务 O1–O6（判别力夹具强化与变异证明）在本任务第二提交补齐，届时更新 §2/§3/§5。
