#pragma once

// text-sender 纯逻辑层（不依赖 windows.h，可在控制台测试工程里独立编译）。
//
// 职责：把「上屏该不该做、走哪条通道、为什么降级」这些判断从 Win32 调用里剥出来，
// 变成可单测的纯函数。§10 第 2 条要求判据有鉴别力：好/坏样本各跑一次，坏样本必须判红。

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace fluxphrase::textsender {

// 剪贴板内容分类（决定能不能「粘贴 + 还原」）。
enum class ClipboardContent {
  kEmpty,          // 空剪贴板：可以碰，还原时清空即可
  kTextOnly,       // 只有纯文本格式：可以碰，还原后内容不变
  kTextWithOther,  // 文本 + 其它格式（HTML/RTF/图片/文件…）：不碰，降级
  kNonTextOnly,    // 只有非文本格式（图片/文件）：不碰，降级
};

// 剪贴板快照。captured=false 表示剪贴板打不开（被别的进程独占）。
struct ClipboardState {
  ClipboardContent content = ClipboardContent::kEmpty;
  bool captured = false;
  bool has_unicode = false;  // 原来有 CF_UNICODETEXT
  bool has_ansi = false;     // 原来有 CF_TEXT（无 Unicode 文本时也按原样还原）
  bool has_oem = false;      // 原来有 CF_OEMTEXT
  std::wstring unicode_text;
  std::wstring ansi_text;
};

// 实际使用的上屏通道。
enum class InjectChannel {
  kClipboard,       // 写剪贴板 → Ctrl+V → 还原剪贴板（默认，兼容性最好）
  kSendInput,       // SendInput Unicode 逐字输入
  kClipboardManual, // 只把文本放进剪贴板，由用户自己按 Ctrl+V（提权窗口降级路径）
};

// 降级/拒绝原因（稳定英文码，用于日志与测试报告；不直接给用户看）。
enum class DegradeReason {
  kNone,
  kEmptyText,
  kNoTarget,
  kSecureDesktop,
  kTargetElevated,
  kTargetElevatedNonTextClipboard,
  kTargetElevatedClipboardBusy,
  kClipboardNonText,
  kClipboardBusy,
  kPasteFailed,
  kSendInputFailed,
  kRemoteSession,
};

// 英文码（ASCII），供日志/报告使用。
const wchar_t* DegradeReasonName(DegradeReason reason);

// 目标窗口探测结果。
struct TargetState {
  bool valid = false;           // 拿得到前台窗口
  bool elevated = false;        // 目标完整性级别高于本进程 ⇒ UIPI 会拦掉注入
  bool secure_desktop = false;  // 当前线程不在 Default 桌面（UAC 安全桌面等）
  bool remote_session = false;  // SM_REMOTESESSION：远程桌面会话
};

// 提权判定（纯函数，可单测）。
//   our_rid_known=false  ⇒ 本进程级别读不到，按 Medium(medium_rid) 当基准
//   their_rid_known=false ⇒ 目标级别读不到，保守按提权处理（UIPI 真会拦）
// 关键点：比较基准必须是本进程的真实级别。在「所有程序都以管理员身份运行」的
// 机器上（our=their=0x3000），若拿写死的 Medium(0x2000) 当基准，同级目标会被
// 误判成提权窗口 ⇒ 上屏被无谓地降级成「只写剪贴板」。
bool IsElevatedTarget(uint32_t our_rid, bool our_rid_known,
                      uint32_t their_rid, bool their_rid_known,
                      uint32_t medium_rid = 0x2000);

// 一次注入的决策结果。
struct InjectionPlan {
  bool allowed = false;       // 能不能尝试上屏
  InjectChannel channel = InjectChannel::kSendInput;
  DegradeReason reason = DegradeReason::kNone;
  bool degraded = false;      // 偏离了用户选择的通道
  bool manual_paste = false;  // 需要用户自己按 Ctrl+V
  bool remote_session = false;// 信息位：会话在远程桌面里（不阻断）
};

// 决策规则（纯函数，全部分支都可单测）：
//   1. 空文本            → 拒绝（kEmptyText）
//   2. 拿不到前台窗口     → 拒绝（kNoTarget）
//   3. 非 Default 桌面    → 拒绝（kSecureDesktop）
//   4. 目标提权（UIPI）   → 只写剪贴板、让用户手动粘贴（kTargetElevated）
//        剪贴板打不开        → 拒绝（kTargetElevatedClipboardBusy）
//        剪贴板含非文本格式  → 拒绝（kTargetElevatedNonTextClipboard）：写了也还原不回来
//   5. mode=sendinput     → 直接逐字输入
//   6. mode=clipboard：
//        剪贴板打不开        → 降级逐字输入（kClipboardBusy）
//        剪贴板含非文本格式  → 降级逐字输入（kClipboardNonText），不碰用户剪贴板
//        否则                → 粘贴 + 还原
InjectionPlan PlanInjection(const std::wstring& text, const std::wstring& mode,
                            const ClipboardState& clipboard, const TargetState& target);

// 一个 Unicode 码点。invalid=true 表示原文里是孤立代理项（半个代理对），无法上屏。
struct CodePoint {
  char32_t value = 0;
  bool valid = true;
};

// UTF-16 → 码点：代理对合并成一个码点（emoji 等增补平面字符），
// 孤立代理项标记 invalid（发送时跳过，不发半个代理项）。
std::vector<CodePoint> Utf16ToCodePoints(const std::wstring& text);

// 一组待发送的 UTF-16 单元（SendInput 一次批处理的内容）。
struct InputGroup {
  std::vector<wchar_t> units;
};

// 把码点分组：一批最多 max_units 个 UTF-16 单元；
// 代理对的两个单元必须落在同一批（不跨批拆开，避免目标应用看到半个代理项）。
std::vector<InputGroup> GroupCodePoints(const std::vector<CodePoint>& code_points,
                                        std::size_t max_units);

// 每字符延时夹取到 [0, 100] 毫秒。
int ClampSendInputDelayMs(int configured);

// 逐字输入的预估耗时（毫秒）：码点数 × 每字符延时。
// 代理对占 2 个 UTF-16 单元，但只算 1 个码点（用户看到的是 1 个字）。
int EstimateTypingDurationMs(const std::vector<CodePoint>& code_points, int delay_per_char_ms);

}  // namespace fluxphrase::textsender
