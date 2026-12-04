#pragma once
#include <string>
#include <vector>
#include "phrasecore/Converter.h"
#include "phrasecore/FluxingCodec.h"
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

}  // namespace fluxmanager
