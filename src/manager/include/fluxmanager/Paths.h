#pragma once

// 路径纯逻辑：只做字符串拼接/拆分，不访问文件系统。
// 契约（Task 0）：
//   JoinPath(dir, name)    —— 只保留一个分隔符；dir 为空返回 name，name 为空返回 dir。
//   PhrasesPathFor(cfg)    —— 取最后一个 '\' 或 '/' 之前的前缀，拼 phrases.yaml；
//                             无分隔符时返回 L"phrases.yaml"（相对当前目录）。

#include <string>

namespace fluxmanager {

std::wstring JoinPath(const std::wstring& dir, const std::wstring& name);

std::wstring PhrasesPathFor(const std::wstring& config_path);

}  // namespace fluxmanager
