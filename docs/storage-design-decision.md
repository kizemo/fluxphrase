# FluxPhrase 存储方案定案（M0 闸门实证）

- 定案日期：2026-12-03（以 M0-report 记录为准）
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
