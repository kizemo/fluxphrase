#include "TextSender.h"

#include "AppLog.h"
#include "fluxconfig/I18n.h"
#include "fluxtextsender/TextSender.h"

namespace fluxphrase::app {
namespace {

// 降级/失败原因 → 给用户看的一句话（走 Tr()，英文界面自动切英文）。
std::wstring MessageFor(fluxphrase::textsender::DegradeReason reason, bool degraded) {
  using fluxphrase::textsender::DegradeReason;
  switch (reason) {
    case DegradeReason::kEmptyText:
      return Tr(L"上屏失败：短语内容为空");
    case DegradeReason::kNoTarget:
      return Tr(L"上屏失败：没有拿到前台窗口");
    case DegradeReason::kSecureDesktop:
      return Tr(L"上屏失败：当前是系统安全桌面（如管理员确认框），无法上屏");
    case DegradeReason::kTargetElevated:
      return Tr(L"目标窗口以管理员身份运行，已把短语复制到剪贴板，请在目标窗口按 Ctrl+V 粘贴");
    case DegradeReason::kTargetElevatedNonTextClipboard:
      return Tr(L"目标窗口以管理员身份运行，且剪贴板里是图片/文件等无法还原的内容，已取消上屏以免破坏你的剪贴板");
    case DegradeReason::kTargetElevatedClipboardBusy:
      return Tr(L"目标窗口以管理员身份运行，且剪贴板被其它程序占用，已取消上屏");
    case DegradeReason::kClipboardNonText:
      return Tr(L"剪贴板里是图片/文件等非文本内容，已改用逐字输入（你的剪贴板没被改动）");
    case DegradeReason::kClipboardBusy:
      return Tr(L"剪贴板被其它程序占用，已改用逐字输入");
    case DegradeReason::kPasteFailed:
      return Tr(L"粘贴没有成功，已改用逐字输入");
    case DegradeReason::kSendInputFailed:
      return Tr(L"上屏失败：逐字输入也没有成功");
    case DegradeReason::kRemoteSession:
      return Tr(L"当前是远程桌面会话，上屏可能受影响");
    case DegradeReason::kNone:
      break;
  }
  if (degraded) return Tr(L"已降级为逐字输入");
  return std::wstring();
}

}  // namespace

SendResult SendTextToForeground(const std::wstring& text, const std::wstring& mode,
                                 int sendinput_delay_ms) {
  SendResult result;
  const auto outcome = fluxphrase::textsender::SendTextToForeground(text, mode, sendinput_delay_ms);
  result.ok = outcome.ok;
  result.channel = fluxphrase::textsender::InjectChannelName(outcome.channel);
  result.degraded = outcome.degraded;
  result.manual_paste = outcome.manual_paste;
  result.reason = fluxphrase::textsender::DegradeReasonName(outcome.reason);
  result.elapsed_ms = outcome.elapsed_ms;
  result.message = MessageFor(outcome.reason, outcome.degraded);

  // 日志：失败记 error，降级记 warn，成功且无降级记 info。
  std::wstring detail = L"inject: channel=" + result.channel + L" reason=" + result.reason +
                        L" elapsed_ms=" + std::to_wstring(result.elapsed_ms);
  if (!outcome.target_class.empty()) detail += L" target_class=" + outcome.target_class;
  if (!outcome.target_title.empty()) detail += L" target_title=" + outcome.target_title;
  if (outcome.remote_session) detail += L" remote_session=1";
  if (!outcome.ok) {
    LogToApp(logging::Level::kError, detail);
  } else if (outcome.degraded || outcome.manual_paste) {
    LogToApp(logging::Level::kWarn, detail);
  } else {
    LogToApp(logging::Level::kInfo, detail);
  }
  return result;
}

bool RestorePendingClipboard() {
  return fluxphrase::textsender::RestorePendingClipboard();
}

}  // namespace fluxphrase::app
