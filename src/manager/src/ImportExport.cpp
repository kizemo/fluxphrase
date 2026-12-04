#include "fluxmanager/ImportExport.h"

#include <windows.h>

#include "fluxmanager/AtomicFile.h"

namespace fluxmanager {

bool PreviewImport(const phrasecore::Library& current,
                   const std::vector<phrasecore::FluxingPhrase>& incoming,
                   ImportPreview* out, std::wstring* err) {
  if (out == nullptr) {
    if (err != nullptr) *err = L"PreviewImport: out is null";
    return false;
  }
  out->candidate = current;
  out->summary = phrasecore::ImportFluxing(out->candidate, incoming);
  out->incoming = incoming;
  if (err != nullptr) err->clear();
  return true;
}

bool ExportToFile(const phrasecore::Library& lib, const std::wstring& target,
                  bool backup_existing, ExportSummary* sum, std::wstring* err) {
  // 1. 纯统计先于一切 I/O：即使后续失败，sum 也已给出损失全貌。
  const std::vector<phrasecore::FluxingPhrase> flat = phrasecore::ExportFluxing(lib);
  ExportSummary s;
  s.exported = (int)flat.size();
  for (const phrasecore::Phrase& p : lib.phrases) {
    if (p.content.empty()) {
      ++s.skipped_empty;
      continue;
    }
    // 孤儿（分类不存在）不导出也不计损失。
    if (p.category_id != 0 && lib.FindCategory(p.category_id) == nullptr) continue;
    if (!p.code.empty()) ++s.dropped_code;
  }
  for (const phrasecore::Category& c : lib.categories) {
    if (c.parent_id != 0) {
      s.hierarchy_dropped = true;
      break;
    }
  }
  if (sum != nullptr) *sum = s;

  // 2. 目标路径校验；目录不算「已存在文件」。
  if (target.empty()) {
    if (err != nullptr) *err = L"ExportToFile: target path is empty";
    return false;
  }
  const DWORD attr = GetFileAttributesW(target.c_str());
  const bool exists =
      attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_DIRECTORY);

  // 3. 可选备份：备份失败即中止，目标字节不动。
  if (backup_existing && exists) {
    std::wstring berr;
    const std::wstring backup = BackupFile(target, &berr);
    if (backup.empty()) {
      if (err != nullptr) *err = L"ExportToFile: backup failed: " + berr;
      return false;
    }
  }

  // 4. 同目录临时文件（计划契约名 .tmp-export，不复用 WriteFileAtomic）。
  const std::wstring tmp = target + L".tmp-export";
  if (!phrasecore::SaveFluxingYaml(tmp, flat)) {
    DeleteFileW(tmp.c_str());
    if (err != nullptr) *err = L"ExportToFile: failed to write temp file: " + tmp;
    return false;
  }

  // 5. 原子替换；失败记错误码、清理 tmp，旧目标字节不动。
  if (!MoveFileExW(tmp.c_str(), target.c_str(),
                   MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
    const DWORD code = GetLastError();
    DeleteFileW(tmp.c_str());
    if (err != nullptr) {
      *err = L"ExportToFile: MoveFileExW failed, error " + std::to_wstring(code);
    }
    return false;
  }
  if (err != nullptr) err->clear();
  return true;
}

}  // namespace fluxmanager
