# Fluxing 资产提取边界盘点（M0，只读调研）

> 源仓库：F:\soft\00selfmade\rime_claude（只读，status=blocked，不触碰其维护链）
> 纪律：每条结论附源文件路径+行号；未找到的写「未找到」；未验证的写「推断」。

## 1. 边界表

| 模块 | 源路径 | 公开 API（签名） | 依赖 | 耦合点（IPC/引擎/rime/全局单例） | 提取判定 | 目标模块 |
|---|---|---|---|---|---|---|
| FluxingTextInjector | include\FluxingTextInjector.h（213 行，header-only 全 inline；.cpp 未找到） | `bool fluxing::InjectTextWithFallback(const std::wstring&)` :204；`bool InjectTextViaClipboard(const std::wstring&)` :167；`void SendTextByUnicode(const std::wstring&)` :118；`bool SendPasteShortcut()` :104；`bool OpenClipboardWithRetry()` :58；`std::wstring ReadClipboardText(bool* had)` :69；`bool WriteClipboardText(const std::wstring&)` :84；`void RestoreClipboardIfUnchanged(const ClipboardRestoreTask&)` :145；`DWORD WINAPI ClipboardRestoreThread(LPVOID)` :157 | windows.h + cstring/memory/string/vector（:38-48）；user32 剪贴板/SendInput、kernel32 CreateThread（Win32 API，无第三方库） | 无（不含 IPC/引擎/rime 头，无全局单例；仅命名空间级常量 :53-55） | 可直接提取 | src/text-sender（M4） |
| ForegroundCapture | WeaselServer\ForegroundCapture.h（51 行）/ ForegroundCapture.cpp（54 行） | `void fluxing::foreground_restore::CaptureFromCurrentThread()` .h:41；`HWND GetHwnd()` .h:45；`DWORD GetThreadId()` .h:48 | windows.h（.h:31）；.cpp:4 include WeaselServer\stdafx.h（PCH） | 进程内全局缓存 g_hwnd/g_tid/g_cs（.cpp:13-20，临界区保护，自包含）；捕获调用点在 IME FocusIn 路径（RimeWithWeasel\RimeWithWeasel.cpp:965），消费方 WeaselServer\PhrasesDialogIPC.cpp:263 | 需解耦：剥 .cpp:4 stdafx.h（windows.h 即可）；捕获调用点需重接线（FluxPhrase 无 IME FocusIn IPC） | src/text-sender（M4） |
| FluxingComponents | WeaselUI\FluxingComponents\ 15 文件：Button.h/.cpp、D2DRenderer.h/.cpp、FluxingTheme.h/.cpp、Label.h/.cpp、Panel.h/.cpp、Toggle.h/.cpp、stdafx.h/.cpp、targetver.h | `fluxing::ui::FluxingD2DRenderer::Instance()` D2DRenderer.h:34、`CreateHwndRenderTarget(HWND)` :46、`ReleaseHwndRenderTarget(HWND)` :52、`GetPhysicalClientRect(HWND, RECT*)` :62、`GetDpi(HWND)` :66；`FluxingTheme::Instance()` FluxingTheme.h:41、`Subscribe(ThemeCallback)` :52、`Unsubscribe(ThemeSubscriptionHandle)` :56；四控件 Button/Toggle/Panel/Label（WndProc + HandlePaint/HandleDpiChanged/HandleDestroy，如 Button.h:72-75、Panel.h:45-48） | D2D1/DWrite/WRL（stdafx.h:20-24）+ std 头（:26-30）；链接库 d2d1.lib/dwrite.lib（推断：按 API 用法，未读 vcxproj） | stdafx.h:32 跨目录 include RimeWithWeasel\FluxingDarkModeBridge.h；三个进程单例（D2DRenderer.h:34、FluxingTheme.h:41、FluxingDarkModeBridge.h:73）自包含可保留；各 .cpp 首 include stdafx PCH（见 §3-2） | 需解耦：替换 stdafx PCH；连带提取 FluxingDarkModeBridge.h/.cpp（其 .cpp:4 亦含 stdafx.h） | src/ui-components（M2/M3） |
| FluxingPhrasesDialog 搜索 | FluxingPhrasesDialog\PhrasesDialog.cpp:10；PhrasesDialog.h:113/:118-119/:136-137 | 无搜索：v0.19.0.32 删 s_hSearch（搜索框）/ApplySearchFilter/Search state machine（PhrasesDialog.cpp:10）；旧实现未找到。对照（本仓库 src\phrase-core\src\Search.cpp）：大小写不敏感 :7-11、子串 :21/:24、匹配 content+分类名 :21-25（category_id==0 不参与 :22）、分类过滤 :19、sort/id 排序 :30-33 | — | — | 参照记录（FluxPhrase 搜索为新增能力，旧对话框无语义可对照） | src/phrase-core Search（已实现，对照差异） |

## 2. 注入器关键事实（已核实部分直接引用）

- InjectText 走 `fluxing::InjectTextWithFallback`（PhrasesDialogIPC.cpp:348-355）：剪贴板+粘贴一次性提交；旧逐字 SendInput ≈3.1ms/字（103 字 ⇒ ~600ms），剪贴板被独占时降级逐字（注释证据 :350-353）。
- AttachThreadInput 已在 v0.19.0.55 删除（v2 F15，证据 PhrasesDialogIPC.cpp:247-274）；悬浮窗备选 = 允许激活+隐藏时恢复前台。

实读补充（本轮盘上核实）：

- 注入器为 header-only：include\FluxingTextInjector.h 213 行全 inline，.cpp 未找到；统一入口 :204-211，返回 true=走了剪贴板路径、false=降级逐字（:202-203 注释）。
- 同一注入器两个调用点：服务端 WeaselServer\PhrasesDialogIPC.cpp:354；客户端 FluxingPhrasesDialog\PhrasesDialog.cpp:457（DefaultInject，无 pipe 降级路径，:453-456 注释）。
- 剪贴板恢复策略：延迟 2000ms（kClipboardRestoreDelayMs :55）；仅当剪贴板内容仍是注入短语且原本有文本时恢复（RestoreClipboardIfUnchanged :145-155）；原本无文本不清空、非文本格式无法恢复（:26-30 注释，已知限制）；恢复线程由注入方进程承载，进程先退则剪贴板留着短语（:192 注释）。
- MT_INJECT 现行行为（PhrasesDialogIPC.cpp:247-274）：主路径 = 客户端「Hide 先于 INJECT」，DestroyWindow 后 foreground 自动归位 user app（:256-258 注释）；服务端仅 best-effort SetForegroundWindow（:263-269，IsWindow 校验、失败不 abort），随后 InjectText（:270）。
- ForegroundCapture 已知限制（ForegroundCapture.h:23-27）：last FocusIn 后用户 Alt+Tab 到别处，缓存仍指旧 edit field；真正「注入时刻的 foreground」需 CBT hook 或全局监听（源仓库标 out of scope）。
- 过时注释警示：ForegroundCapture.h:16-21 与 RimeWithWeasel\RimeWithWeasel.cpp:964 仍描述已删除的 AttachThreadInput 流程，以 PhrasesDialogIPC.cpp:250-262 现行注释为准。

## 3. 提取风险与解耦清单

1. WeaselServer PCH：WeaselServer\ForegroundCapture.cpp:4 `#include "stdafx.h"`（WeaselServer\stdafx.h）。剥离后 windows.h 即可（.h:31 仅依赖 windows.h；.cpp 全部用 Win32 API）。
2. FluxingComponents PCH：各 .cpp 首 include 均为 stdafx.h（Button.cpp:7、D2DRenderer.cpp:14、Label.cpp:7、FluxingTheme.cpp:14、Panel.cpp:8、Toggle.cpp:9、stdafx.cpp:8）。依赖面已在 WeaselUI\FluxingComponents\stdafx.h:18-32 列全（targetver.h/windows.h/unknwn.h/d2d1.h/dwrite.h/wrl/client.h + functional/memory/string/vector/utility），无其他 WeaselUI 内部头 ⇒ 替换为独立等价 PCH 或直接 include。
3. 跨目录桥接：stdafx.h:32 include "FluxingDarkModeBridge.h"，真身 RimeWithWeasel\FluxingDarkModeBridge.h/.cpp，需连带提取。其 .h 仅依赖 std+windows.h（:28-33），无 rime/IPC；其 .cpp:4 亦 include stdafx.h（WeaselUI PCH，.cpp:3 注释），同样剥离。
4. 全局单例/状态：FluxingD2DRenderer::Instance()（D2DRenderer.h:34）、FluxingTheme::Instance()（FluxingTheme.h:41）、FluxingDarkModeBridge::Get()（FluxingDarkModeBridge.h:73）均为进程单例、自包含、可保留；D2DRenderer.h:3-7 注释明确与 WeaselPanel 不共享 factory（WeaselPanel 自建）⇒ 提取不连带 WeaselPanel。ForegroundCapture.cpp:13-20 为进程内全局缓存（临界区保护），语义自包含。
5. 调用点重接线（FluxPhrase 没有这些宿主路径，需新接线）：捕获调用点 RimeWithWeasel\RimeWithWeasel.cpp:965（IME FocusIn handler，:960-964 注释）；消费点 WeaselServer\PhrasesDialogIPC.cpp:263（GetHwnd）/:270（InjectText）；客户端注入 FluxingPhrasesDialog\PhrasesDialog.cpp:457。
6. IPC 层仅参考不提取：WeaselServer\PhrasesDialogIPC.cpp:7-13 include FluxingPipeProtocol.h/WeaselUtility.h/WeaselIPC.h 等，:21-27 pipe/进程静态状态，:289-332 CreateProcess 拉子进程 + --pipe 命令行（:308-309）；客户端 FluxingPhrasesDialog\PipeClient.cpp:4-6（stdafx + FluxingPipeProtocol.h）、PhrasesDialog.h:276-278（s_pipeName/s_pipeClient）。协议真身 include\FluxingPipeProtocol.h（源仓库已知坑：不在 WeaselServer\ 下）。M2 改进程内后此层仅作交互时序参考。
7. 过时注释（不作证据）：WeaselServer\WeaselServerApp.cpp:363-364 声称 %APPDATA%\Rime\phrases.yaml（实际 :366-367 走 WeaselUserDataPath()，见 §5）；ForegroundCapture.h:16-21 与 RimeWithWeasel.cpp:964 描述已删的 AttachThreadInput；FluxingPhrasesDialog\PhrasesDialog.h:21-22 声称「Phrase 只保留 text」，与 :68-71（text+category）矛盾（v0.19.0.35 加回，:65-67 注释）。

## 4. 对后续里程碑的输入

- M2（manager-window）：FluxingPhrasesDialog 基座改造范围 = 剥离子进程+命名 pipe 架构（PhrasesDialogIPC.cpp:289-332 启动链、PipeClient.cpp、PhrasesDialog.h:276-278 pipe 状态），改进程内；保留交互骨架（顶部 input+Add、ListView、底部按钮、选中→fill input→Edit：PhrasesDialog.h:5-9）与「Hide 先于 INJECT」时序（PhrasesDialog.h:46-52 HideWithoutDisconnect + PhrasesDialog.cpp:30-36 g_hideKeepPipe 窗口期标志）、Hide 前 FlushSave 落盘纪律（PhrasesDialog.h:17/:20）；数据模型 Phrase{text,category}（PhrasesDialog.h:68-71）需适配 phrase-core 富模型（YAML 读写已由 M0 codec 承接，对话框 LoadPhrases/SavePhrases :76-78 仅参考）；搜索框为新增能力（旧对话框无搜索，PhrasesDialog.cpp:10）；DPI 缩放参照 PhrasesDialog.h:152-156（s_dpiScale/GetDpiForWindow）。
- M3（ui-float-panel）：FluxingComponents 可复制清单 = 15 文件全量（Button.h/.cpp、D2DRenderer.h/.cpp、FluxingTheme.h/.cpp、Label.h/.cpp、Panel.h/.cpp、Toggle.h/.cpp、stdafx.h/.cpp、targetver.h）+ 连带 RimeWithWeasel\FluxingDarkModeBridge.h/.cpp（解耦项见 §3-2/3）；DPI 处理位置 = D2DRenderer.h:54-66（GetPhysicalClientRect :62 / GetDpi :66）+ 各控件 HandleDpiChanged（Button.h:74、Toggle.h:59、Panel.h:47、Label.h:41）；主题处理位置 = FluxingTheme.h:41-56（单例+订阅）+ FluxingDarkModeBridge.h:80-87（注册表 AppsUseLightTheme 刷新）。
- M4（text-sender）：注入器提取判定 + 需补齐的还原/SendInput 模式 = 判定「可直接提取」（header-only 零耦合，§1）；两模式已齐备——剪贴板+Ctrl+V 主路径（InjectTextViaClipboard :167-200）与逐字 KEYEVENTF_UNICODE 降级（SendTextByUnicode :118-135），2s 延迟条件恢复（:55/:145-155/:192）；需补齐的是调用方时序（Hide 先于 INJECT，见 M2）与 ForegroundCapture 捕获接线（§3-5）；已知限制（非文本剪贴板无法恢复 :26-30、Alt+Tab 后缓存陈旧 ForegroundCapture.h:23-27）留 M4 决策取舍。

## 5. 顺带抽查：%APPDATA% 位置声称（携带义务）

- 声称源：本仓库 docs\phrases-yaml-format-guide.md:11「位置：`%APPDATA%\Fluxing\phrases.yaml`（Fluxing 用户目录）」。
- 代码侧证据链（只读核实）：WeaselServer\WeaselServerApp.cpp:366-367 `WeaselUserDataPath() / L"phrases.yaml"` → RimeWithWeasel\WeaselUtility.cpp:8-10 转发 `ResolveFluxingUserDataPath()`（声明 include\WeaselUtility.h:40）→ include\FluxingUserPaths.h:63-84：先读 HKCU\Software\Fluxing\Weasel :: RimeUserDir（:65-72），强制末级目录名 fluxing 后缀（:77，EnsureFluxingUserDataSuffix :27-58）；注册表缺失时回退 `%AppData%\fluxing`（:82）。
- 结论：**声称已核实（默认位置）**。两点补充：① 注册表可把用户目录重定向（如 D 盘），但末级目录名强制 fluxing，故默认安装即 %APPDATA%\Fluxing\phrases.yaml（推断：安装器默认写入值未读）（Windows 路径大小写不敏感，Fluxing/fluxing 等价）；② WeaselServerApp.cpp:363-364 的「%APPDATA%\Rime」为过时注释，不作证据。
- 纪律声明：本抽查仅读源代码，未打开/读取/触碰用户真实 %APPDATA% 下任何数据文件。
