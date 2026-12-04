#pragma once
#include <string>

#include "phrasecore/Model.h"

namespace fluxmanager {

// 原子写：同目录临时文件 + FlushFileBuffers + CloseHandle +
// MoveFileExW(MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)。
// 成功 true；失败 false 且 err 写入可读原因（不得吞错、不写日志静默）。
// 失败时：旧文件字节不动、临时文件被删除、临时文件名形如 path + ".tmp-" + pid (+序号)。
bool WriteFileAtomic(const std::wstring& path, const std::string& bytes, std::wstring* err);

// 序列化 Library 为 UTF-8 无 BOM 的 library.yaml（version: 1）后原子写入。
bool SaveLibraryAtomic(const std::wstring& path, const phrasecore::Library& lib, std::wstring* err);

// 备份 path → path + ".bak-" + yyyyMMdd-HHmmss；同名则依次追加 "-1"、"-2"…
// 返回备份文件的完整路径；失败返回空串且 err 非空。
std::wstring BackupFile(const std::wstring& path, std::wstring* err);

// 备份名后缀：base_path + ".bak-" + yyyyMMdd-HHmmss（collision_index > 0 时追加 "-N"）。
std::wstring TimestampSuffix(const std::wstring& base_path, int collision_index);

}  // namespace fluxmanager
