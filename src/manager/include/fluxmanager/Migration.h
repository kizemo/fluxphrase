#pragma once

// 整机迁移包：把「短语库 + 应用设置」打包成一个文件，换机一键带走。
//
// 格式（UTF-8 纯文本，字段名与顺序固定）：
//   FLUXPHRASE-MIGRATION-1
//   app: 1.5.0
//   library: <base64 编码的 phrases.yaml 字节>
//   config: <base64 编码的 config.yaml 字节>
//
// 载荷用 base64 ⇒ 任意字节（含 BOM / 换行 / 中文 / 二进制）都能无损往返，
// 且不引第三方依赖（编解码在 Migration.cpp 内自写）。
//
// 分层：本模块只依赖 phrasecore 与 fluxmanager::AtomicFile，
// 不依赖 yaml-cpp —— 配置以「原始字节」进包，导入时由调用方写回文件再重载。

#include <string>

#include "phrasecore/Model.h"

namespace fluxmanager {

// 解析出来的迁移包内容。
struct MigrationPackage {
  std::wstring app_version;   // 导出方的版本号（仅供显示）
  std::string library_bytes;  // phrases.yaml 原始字节
  std::string config_bytes;   // config.yaml 原始字节（可为空）
};

// base64 编解码（标准字母表 + '=' 填充，无换行）。
// 解码遇到非法字符 / 长度不是 4 的倍数 ⇒ 返回 false 且 out 不变。
std::string Base64Encode(const std::string& bytes);
bool Base64Decode(const std::string& text, std::string* out);

// 生成包内容（纯内存，不碰磁盘）。序列化失败返回空串。
std::string BuildMigrationPackageBytes(const phrasecore::Library& lib,
                                       const std::string& config_bytes,
                                       const std::wstring& app_version);

// 解析包内容；失败返回 false 且 err 写入原因（不写任何文件）。
// 校验链：头部 → 字段齐全 → base64 合法 → 短语库字节能被解析成合法库。
bool ParseMigrationPackageBytes(const std::string& bytes, MigrationPackage* out,
                                 std::wstring* err);

// 解析包文件（只读）。缺文件 / 头部不对 / 载荷损坏都返回 false。
bool ParseMigrationPackageFile(const std::wstring& path, MigrationPackage* out,
                                std::wstring* err);

// 导出整机迁移包：序列化 → 目标校验 → 可选备份（失败即中止）→ 原子写。
// 失败时旧目标字节不动、临时文件已清。
bool ExportMigrationPackage(const phrasecore::Library& lib, const std::string& config_bytes,
                            const std::wstring& app_version, const std::wstring& target,
                            bool backup_existing, std::wstring* err);

}  // namespace fluxmanager
