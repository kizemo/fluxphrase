#pragma once

// 导出 / 导入用的无损短语库文件格式（Task 7）。
//
// 与程序自己的 phrases.yaml 同构：version / next_id / categories(id,name,parent_id,sort) /
// phrases(id,content,code,category_id,sort,create_time,update_time)，额外多一个顶层 format
// 标记便于识别。短语正文、编码、分类归属、分类层级、排序、时间戳全部保留，
// 因此「导出 → 导入」可以还原完整信息（有损的 Fluxing YAML 导出不在此列）。

#include <string>

#include "phrasecore/Model.h"

namespace phrasecore {

// 顶层 format 字段的值。解析时允许缺失（兼容用户手改过的 phrases.yaml）。
inline constexpr wchar_t kLibraryFormatTag[] = L"fluxphrase-library";

// 序列化为 UTF-8 无 BOM 字节流。失败返回 false（bytes 内容不可用）。
bool SerializeLibraryFile(const Library& lib, std::string* bytes);

// 解析字节流。成功时 out 被整体替换；失败返回 false 并把原因写进 err。
// 不备份、不写任何文件：导入的是用户自己挑的文件，出错不能动它。
bool ParseLibraryBytes(const std::string& bytes, Library* out, std::wstring* err);

// 解析文件（只读）。缺文件 / 不是本格式 / 结构损坏都返回 false。
bool ParseLibraryFile(const std::wstring& path, Library* out, std::wstring* err);

}  // namespace phrasecore
