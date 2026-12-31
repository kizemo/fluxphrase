#pragma once

// 路径纯逻辑：只做字符串拼接/拆分，不访问文件系统。
// 契约（Task 0）：
//   JoinPath(dir, name)    —— 只保留一个分隔符；dir 为空返回 name，name 为空返回 dir。
//   PhrasesPathFor(cfg)    —— 取最后一个 '\' 或 '/' 之前的前缀，拼 phrases.yaml；
//                             无分隔符时返回 L"phrases.yaml"（相对当前目录）。
//   SameFilePath(a, b)     —— 两个路径是否指向同一个文件（Task 7：导出时拒绝写回自己的库）。
//                             规范化 + 大小写不敏感比较，不访问文件内容。

#include <string>

namespace fluxmanager {

std::wstring JoinPath(const std::wstring& dir, const std::wstring& name);

std::wstring PhrasesPathFor(const std::wstring& config_path);

// 规范化（GetFullPathNameW）后按 Windows 语义比较（大小写不敏感）。
// 任一路径为空 ⇒ false；路径过长无法规范化时退回原串比较。
bool SameFilePath(const std::wstring& a, const std::wstring& b);

}  // namespace fluxmanager
