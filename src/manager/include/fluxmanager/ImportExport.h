#pragma once
#include <string>
#include <vector>
#include "phrasecore/Converter.h"
#include "phrasecore/FluxingCodec.h"
#include "phrasecore/LibraryFile.h"
#include "phrasecore/LibraryMerge.h"
#include "phrasecore/Model.h"

namespace fluxmanager {

struct ImportPreview {
  phrasecore::Library candidate;                    // current 拷贝 + 预演导入结果
  phrasecore::ImportReport summary;                 // 复用 Converter 的统计，不另造
  std::vector<phrasecore::FluxingPhrase> incoming;  // 输入条目原样拷贝
};

struct ExportSummary {
  int exported = 0;          // 实际写出的条目数 = ExportFluxing(lib).size()
  int skipped_empty = 0;     // lib 中 content 为空的短语数
  int dropped_code = 0;      // 非孤儿、非空 content 且 code 非空的短语数
  bool hierarchy_dropped = false;  // 存在 parent_id != 0 的分类
};

// 纯内存预演：在 current 的拷贝上导入，current 绝不修改。
// out 为空 ⇒ false + err；否则恒 true（无失败路径）。
bool PreviewImport(const phrasecore::Library& current,
                   const std::vector<phrasecore::FluxingPhrase>& incoming,
                   ImportPreview* out, std::wstring* err);

// 有损导出为 Fluxing YAML。顺序：纯统计先于一切 I/O → 目标校验 →
// 可选备份（失败即中止，目标不动）→ tmp 写入 → MoveFileExW 原子替换。
// 失败时旧目标字节不动、tmp 清理；sum 非空即写入（即使 I/O 失败）。
bool ExportToFile(const phrasecore::Library& lib, const std::wstring& target,
                  bool backup_existing, ExportSummary* sum, std::wstring* err);

// ---- 无损短语库导出 / 导入（Task 7）----
// 与上面的 Fluxing 有损导出并存但互不干扰：既有 ExportToFile / PreviewImport
// 及其断言一律不动，新能力走下面的独立函数。

// 无损导出的统计。backup_path 非空 = 导出前把同名旧文件备份到了这个路径。
struct LibraryExportSummary {
  int phrases = 0;              // 导出的短语数
  int categories = 0;           // 导出的分类数
  std::wstring backup_path;     // 同名旧文件的备份路径（空 = 没有备份）
};

// 无损导入的预演结果：candidate 是「合并后」的库，尚未落盘。
struct LibraryImportPreview {
  phrasecore::Library candidate;
  phrasecore::LibraryMergeStats stats;
  bool restored = false;  // true = 当前库为空，走了原样恢复（id 逐字保留）
};

// 无损导出：把 lib 写成短语库文件。
// 短语正文、编码、分类归属、分类层级、排序、时间戳全部保留。
// 顺序：序列化 → 目标校验 → 可选备份（失败即中止）→ 原子写。
// 失败时旧目标字节不动、临时文件已清；sum 非空即写入（即使后续失败）。
bool ExportLibraryToFile(const phrasecore::Library& lib, const std::wstring& target,
                         bool backup_existing, LibraryExportSummary* sum, std::wstring* err);

// 无损导入预演：在 current 的拷贝上合并 incoming，current 绝不修改。
bool PreviewLibraryImport(const phrasecore::Library& current,
                           const phrasecore::Library& incoming,
                           LibraryImportPreview* out, std::wstring* err);

}  // namespace fluxmanager
