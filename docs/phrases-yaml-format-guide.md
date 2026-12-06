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
| G7 | 引号内首尾空白 / 内嵌引号 | 空白保留（Task 7 闸门夹具实证）；内嵌引号剥一对后稳定往返（源码行为，闸门夹具未断言） | 可用，但保存不转义 ⇒ 非 Fluxing 解析器可能误读 |
| G8 | `- text: ""` 空文本条目 | 加载保留空条目；保存跳过 | 加载/保存不对称 |

## 6. 单行文本边界

text 必须是**单行**字符串。任何 `\n`/`\r` 都会破坏条目结构（G6）。FluxPhrase 导入时含换行的文本按 Fluxing 行为解析（残片），导出时 UI 必须提示「多行文本不被 Fluxing 支持」（M2 落实）。

## 7. 超集存储推断（静态；已由 Task 7 闸门实证定案，见 docs/storage-design-decision.md）

在 phrases.yaml 中追加 `fluxphrase:` 扩展节（分类表/id/排序/时间戳）会被 G2/G3/G4 机制污染或派生幻影条目 ⇒ **大概率不容忍**（v2 §4.2 静态推断）。注释型扩展加载容忍但保存必丢（G5）⇒ 有损往返无论如何存在，必须在文档与 UI 明示。定案见 `docs/storage-design-decision.md`。

## 8. FluxPhrase 侧口径

- FluxPhrase 自用 `library.yaml`（yaml-cpp，UTF-8 无 BOM，version: 1），与本格式**不同文件、各存一份**（用户裁决 #2）。
- 互通走转换器：导入按分类名匹配/新建、空分类落默认分类（category_id=0）、去重 content+分类名、code 置空；导出压平取叶子名、默认分类写空、code/排序/时间戳不携带（v2 §4.3）。
