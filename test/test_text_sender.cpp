// text-sender 单测 + 兼容矩阵注入探针。
//
// 用法：
//   text-sender-tests.exe                 跑单测（退出码 0 = 全绿）
//   text-sender-tests.exe --inject <文本> [--mode clipboard|sendinput] [--delay ms]
//   text-sender-tests.exe --probe          打印剪贴板/前台窗口探测结果
//
// 探针模式供 tools/m4-compat-matrix.ps1 调用：对当前前台窗口真实上屏一次。

#include "harness.h"

#include <chrono>
#include <cstdio>
#include <string>
#include <thread>
#include <vector>

#include "fluxtextsender/TextSender.h"
#include "fluxtextsender/TextSenderCore.h"

using fluxphrase::textsender::ClipboardContent;
using fluxphrase::textsender::ClipboardState;
using fluxphrase::textsender::CodePoint;
using fluxphrase::textsender::DegradeReason;
using fluxphrase::textsender::InjectChannel;
using fluxphrase::textsender::InjectionPlan;
using fluxphrase::textsender::TargetState;

namespace {

ClipboardState MakeClipboard(ClipboardContent content, bool captured = true) {
  ClipboardState state;
  state.content = content;
  state.captured = captured;
  state.has_unicode = content == ClipboardContent::kTextOnly ||
                      content == ClipboardContent::kTextWithOther;
  state.unicode_text = L"original clipboard text";
  return state;
}

TargetState MakeTarget(bool valid = true, bool elevated = false, bool secure = false,
                       bool remote = false) {
  TargetState target;
  target.valid = valid;
  target.elevated = elevated;
  target.secure_desktop = secure;
  target.remote_session = remote;
  return target;
}

// MSVC C++ mode rejects universal character names for surrogates (\uD83D),
// so the UTF-16 units are assembled explicitly.
std::wstring MakeSurrogatePair() {
  std::wstring s;
  s.push_back(static_cast<wchar_t>(0xD83D));
  s.push_back(static_cast<wchar_t>(0xDE00));
  return s;
}

std::wstring MakeLoneHighSurrogate() {
  std::wstring s;
  s.push_back(static_cast<wchar_t>(0xD83D));
  return s;
}

std::wstring MakeLoneLowSurrogate() {
  std::wstring s;
  s.push_back(static_cast<wchar_t>(0xDE00));
  return s;
}
}  // namespace

// ---------- UTF-16 → 码点 ----------

TEST_CASE(test_utf16_to_codepoints_ascii) {
  const auto cps = fluxphrase::textsender::Utf16ToCodePoints(L"AB");
  CHECK_EQ(cps.size(), static_cast<size_t>(2));
  CHECK(cps[0].valid);
  CHECK(cps[1].valid);
  CHECK_EQ(static_cast<unsigned long>(cps[0].value), 0x41ul);
  CHECK_EQ(static_cast<unsigned long>(cps[1].value), 0x42ul);
}

TEST_CASE(test_utf16_to_codepoints_cjk) {
  const auto cps = fluxphrase::textsender::Utf16ToCodePoints(L"\u4E2D\u6587");
  CHECK_EQ(cps.size(), static_cast<size_t>(2));
  CHECK_EQ(static_cast<unsigned long>(cps[0].value), 0x4E2Dul);
  CHECK_EQ(static_cast<unsigned long>(cps[1].value), 0x6587ul);
}

// 代理对必须合并成一个码点（增补平面），不能当成两个独立字符。
TEST_CASE(test_utf16_to_codepoints_surrogate_pair) {
  const auto cps = fluxphrase::textsender::Utf16ToCodePoints(MakeSurrogatePair());
  CHECK_EQ(cps.size(), static_cast<size_t>(1));
  CHECK(cps[0].valid);
  CHECK_EQ(static_cast<unsigned long>(cps[0].value), 0x1F600ul);
}

// 孤立代理项无法上屏 ⇒ 标记 invalid（负样本：坏样本必须被判红）。
TEST_CASE(test_utf16_to_codepoints_lone_surrogate_invalid) {
  const auto high = fluxphrase::textsender::Utf16ToCodePoints(MakeLoneHighSurrogate());
  CHECK_EQ(high.size(), static_cast<size_t>(1));
  CHECK(!high[0].valid);
  const auto low = fluxphrase::textsender::Utf16ToCodePoints(MakeLoneLowSurrogate());
  CHECK_EQ(low.size(), static_cast<size_t>(1));
  CHECK(!low[0].valid);
  // 好样本对照：完整代理对 valid，孤立代理 invalid。
  const auto pair = fluxphrase::textsender::Utf16ToCodePoints(MakeSurrogatePair());
  CHECK(pair[0].valid);
}

// ---------- 分批 ----------

// 代理对的两个 UTF-16 单元必须落在同一批（不跨批拆开）。
TEST_CASE(test_group_keeps_surrogate_pair_together) {
  const auto cps = fluxphrase::textsender::Utf16ToCodePoints(MakeSurrogatePair());
  const auto groups = fluxphrase::textsender::GroupCodePoints(cps, 2);
  CHECK_EQ(groups.size(), static_cast<size_t>(1));
  CHECK_EQ(groups[0].units.size(), static_cast<size_t>(2));
  CHECK_EQ(static_cast<unsigned long>(groups[0].units[0]), 0xD83Dul);
  CHECK_EQ(static_cast<unsigned long>(groups[0].units[1]), 0xDE00ul);
}

TEST_CASE(test_group_respects_max_units) {
  const auto cps = fluxphrase::textsender::Utf16ToCodePoints(L"0123456789");
  const auto groups = fluxphrase::textsender::GroupCodePoints(cps, 4);
  CHECK_EQ(groups.size(), static_cast<size_t>(3));
  CHECK_EQ(groups[0].units.size(), static_cast<size_t>(4));
  CHECK_EQ(groups[2].units.size(), static_cast<size_t>(2));
}

TEST_CASE(test_group_skips_invalid_surrogates) {
  const auto cps = fluxphrase::textsender::Utf16ToCodePoints(L"A" + MakeLoneHighSurrogate() + L"B");
  const auto groups = fluxphrase::textsender::GroupCodePoints(cps, 8);
  size_t total = 0;
  for (const auto& group : groups) total += group.units.size();
  CHECK_EQ(total, static_cast<size_t>(2));  // 孤立代理项被跳过
}

// ---------- 通道决策 ----------

TEST_CASE(test_plan_clipboard_happy_path) {
  const InjectionPlan plan = fluxphrase::textsender::PlanInjection(
      L"hello", L"clipboard", MakeClipboard(ClipboardContent::kTextOnly), MakeTarget());
  CHECK(plan.allowed);
  CHECK(plan.channel == InjectChannel::kClipboard);
  CHECK(!plan.degraded);
  CHECK(!plan.manual_paste);
  CHECK(plan.reason == DegradeReason::kNone);
}

// 非文本剪贴板（图片/文件/HTML）⇒ 不碰用户剪贴板，降级逐字输入。
TEST_CASE(test_plan_clipboard_non_text_degrades) {
  const InjectionPlan plan = fluxphrase::textsender::PlanInjection(
      L"hello", L"clipboard", MakeClipboard(ClipboardContent::kTextWithOther), MakeTarget());
  CHECK(plan.allowed);
  CHECK(plan.channel == InjectChannel::kSendInput);
  CHECK(plan.degraded);
  CHECK(plan.reason == DegradeReason::kClipboardNonText);
}

TEST_CASE(test_plan_clipboard_non_text_only_degrades) {
  const InjectionPlan plan = fluxphrase::textsender::PlanInjection(
      L"hello", L"clipboard", MakeClipboard(ClipboardContent::kNonTextOnly), MakeTarget());
  CHECK(plan.allowed);
  CHECK(plan.channel == InjectChannel::kSendInput);
  CHECK(plan.degraded);
  CHECK(plan.reason == DegradeReason::kClipboardNonText);
}

TEST_CASE(test_plan_clipboard_busy_degrades) {
  const InjectionPlan plan = fluxphrase::textsender::PlanInjection(
      L"hello", L"clipboard", MakeClipboard(ClipboardContent::kTextOnly, false), MakeTarget());
  CHECK(plan.allowed);
  CHECK(plan.channel == InjectChannel::kSendInput);
  CHECK(plan.degraded);
  CHECK(plan.reason == DegradeReason::kClipboardBusy);
}

// sendinput 模式不受剪贴板内容影响（好样本对照：同一坏剪贴板，通道不变）。
TEST_CASE(test_plan_sendinput_mode_ignores_clipboard) {
  const InjectionPlan plan = fluxphrase::textsender::PlanInjection(
      L"hello", L"sendinput", MakeClipboard(ClipboardContent::kNonTextOnly), MakeTarget());
  CHECK(plan.allowed);
  CHECK(plan.channel == InjectChannel::kSendInput);
  CHECK(!plan.degraded);
  CHECK(plan.reason == DegradeReason::kNone);
}

// 提权窗口 ⇒ UIPI 拦注入 ⇒ 只把文本放进剪贴板、让用户手动粘贴。
TEST_CASE(test_plan_elevated_target_manual_paste) {
  const InjectionPlan plan = fluxphrase::textsender::PlanInjection(
      L"hello", L"clipboard", MakeClipboard(ClipboardContent::kTextOnly), MakeTarget(true, true));
  CHECK(plan.allowed);
  CHECK(plan.channel == InjectChannel::kClipboardManual);
  CHECK(plan.manual_paste);
  CHECK(plan.degraded);
  CHECK(plan.reason == DegradeReason::kTargetElevated);
}

// 提权窗口 + 剪贴板含还原不回来的非文本格式 => 必须拒绝上屏，绝不覆盖用户剪贴板（R5）。
TEST_CASE(test_plan_elevated_non_text_clipboard_rejected) {
  const InjectionPlan plan = fluxphrase::textsender::PlanInjection(
      L"hello", L"clipboard", MakeClipboard(ClipboardContent::kTextWithOther),
      MakeTarget(true, true));
  CHECK(!plan.allowed);
  CHECK(plan.reason == DegradeReason::kTargetElevatedNonTextClipboard);
  CHECK(!plan.manual_paste);
}

TEST_CASE(test_plan_elevated_non_text_only_rejected) {
  const InjectionPlan plan = fluxphrase::textsender::PlanInjection(
      L"hello", L"clipboard", MakeClipboard(ClipboardContent::kNonTextOnly),
      MakeTarget(true, true));
  CHECK(!plan.allowed);
  CHECK(plan.reason == DegradeReason::kTargetElevatedNonTextClipboard);
}

// 提权窗口 + 剪贴板打不开 => 同样拒绝（写不进去也还原不了）。
TEST_CASE(test_plan_elevated_clipboard_busy_rejected) {
  const InjectionPlan plan = fluxphrase::textsender::PlanInjection(
      L"hello", L"clipboard", MakeClipboard(ClipboardContent::kTextOnly, false),
      MakeTarget(true, true));
  CHECK(!plan.allowed);
  CHECK(plan.reason == DegradeReason::kTargetElevatedClipboardBusy);
}

// 鉴别力负控：同样是提权目标，纯文本剪贴板（好样本）必须仍然放行，
// 非文本剪贴板（坏样本）必须拒绝 —— 两者结论必须相反。
TEST_CASE(test_plan_elevated_good_vs_bad_clipboard_differ) {
  const InjectionPlan good = fluxphrase::textsender::PlanInjection(
      L"hello", L"clipboard", MakeClipboard(ClipboardContent::kTextOnly), MakeTarget(true, true));
  const InjectionPlan bad = fluxphrase::textsender::PlanInjection(
      L"hello", L"clipboard", MakeClipboard(ClipboardContent::kNonTextOnly), MakeTarget(true, true));
  CHECK(good.allowed);
  CHECK(!bad.allowed);
  CHECK(good.reason != bad.reason);
  CHECK(good.channel != bad.channel);
}

// 英文码必须稳定（写进日志与报告的判据）。
TEST_CASE(test_degrade_reason_names) {
  CHECK_EQ(std::wstring(fluxphrase::textsender::DegradeReasonName(
                DegradeReason::kTargetElevatedNonTextClipboard)),
           std::wstring(L"target_elevated_non_text_clipboard"));
  CHECK_EQ(std::wstring(fluxphrase::textsender::DegradeReasonName(
                DegradeReason::kTargetElevatedClipboardBusy)),
           std::wstring(L"target_elevated_clipboard_busy"));
  CHECK_EQ(std::wstring(fluxphrase::textsender::DegradeReasonName(DegradeReason::kTargetElevated)),
           std::wstring(L"target_elevated"));
}

// ---------- 提权判定 ----------

// 同级不是提权。这一条是回归用例：以前兜底分支拿写死的 Medium 当基准，
// 在「所有程序都以管理员身份运行」的机器上把同级目标误判成提权窗口。
TEST_CASE(test_elevated_target_same_level_is_not_elevated) {
  CHECK(!fluxphrase::textsender::IsElevatedTarget(0x3000, true, 0x3000, true));
}

TEST_CASE(test_elevated_target_higher_level_is_elevated) {
  CHECK(fluxphrase::textsender::IsElevatedTarget(0x2000, true, 0x3000, true));
}

TEST_CASE(test_elevated_target_lower_level_is_not_elevated) {
  CHECK(!fluxphrase::textsender::IsElevatedTarget(0x3000, true, 0x2000, true));
}

// 读不到目标的级别 ⇒ 保守按提权处理。
TEST_CASE(test_elevated_target_unknown_target_level_is_conservative) {
  CHECK(fluxphrase::textsender::IsElevatedTarget(0x3000, true, 0, false));
}

// 读不到本进程级别 ⇒ 拿 Medium 当基准。
TEST_CASE(test_elevated_target_unknown_own_level_uses_medium_baseline) {
  CHECK(fluxphrase::textsender::IsElevatedTarget(0, false, 0x3000, true));
  CHECK(!fluxphrase::textsender::IsElevatedTarget(0, false, 0x2000, true));
}

// 鉴别力负控：同级别与高一级必须给出相反结论，否则判据没有分辨力。
TEST_CASE(test_elevated_target_good_vs_bad_samples_differ) {
  const bool same = fluxphrase::textsender::IsElevatedTarget(0x3000, true, 0x3000, true);
  const bool higher = fluxphrase::textsender::IsElevatedTarget(0x3000, true, 0x4000, true);
  CHECK(!same);
  CHECK(higher);
}

TEST_CASE(test_plan_secure_desktop_rejected) {
  const InjectionPlan plan = fluxphrase::textsender::PlanInjection(
      L"hello", L"clipboard", MakeClipboard(ClipboardContent::kTextOnly),
      MakeTarget(true, false, true));
  CHECK(!plan.allowed);
  CHECK(plan.reason == DegradeReason::kSecureDesktop);
}

TEST_CASE(test_plan_no_target_rejected) {
  const InjectionPlan plan = fluxphrase::textsender::PlanInjection(
      L"hello", L"clipboard", MakeClipboard(ClipboardContent::kTextOnly), MakeTarget(false));
  CHECK(!plan.allowed);
  CHECK(plan.reason == DegradeReason::kNoTarget);
}

TEST_CASE(test_plan_empty_text_rejected) {
  const InjectionPlan plan = fluxphrase::textsender::PlanInjection(
      L"", L"clipboard", MakeClipboard(ClipboardContent::kTextOnly), MakeTarget());
  CHECK(!plan.allowed);
  CHECK(plan.reason == DegradeReason::kEmptyText);
}

TEST_CASE(test_plan_remote_session_flagged_but_allowed) {
  const InjectionPlan plan = fluxphrase::textsender::PlanInjection(
      L"hello", L"clipboard", MakeClipboard(ClipboardContent::kTextOnly),
      MakeTarget(true, false, false, true));
  CHECK(plan.allowed);
  CHECK(plan.remote_session);
}

// 鉴别力负控：好样本与坏样本必须给出不同结论，否则判据没有分辨力。
TEST_CASE(test_plan_good_vs_bad_samples_differ) {
  const InjectionPlan good = fluxphrase::textsender::PlanInjection(
      L"hello", L"clipboard", MakeClipboard(ClipboardContent::kTextOnly), MakeTarget());
  const InjectionPlan bad = fluxphrase::textsender::PlanInjection(
      L"hello", L"clipboard", MakeClipboard(ClipboardContent::kNonTextOnly), MakeTarget());
  CHECK(good.channel != bad.channel);
  CHECK(good.reason != bad.reason);
  CHECK(good.degraded != bad.degraded);
}

// ---------- 速率 ----------

TEST_CASE(test_delay_clamp) {
  CHECK_EQ(fluxphrase::textsender::ClampSendInputDelayMs(-5), 0);
  CHECK_EQ(fluxphrase::textsender::ClampSendInputDelayMs(3), 3);
  CHECK_EQ(fluxphrase::textsender::ClampSendInputDelayMs(999), 100);
}

TEST_CASE(test_duration_estimate_counts_code_points) {
  const auto cps = fluxphrase::textsender::Utf16ToCodePoints(L"AB" + MakeSurrogatePair());
  // 3 个码点（emoji 算 1 个字），每字 3ms ⇒ 9ms
  CHECK_EQ(fluxphrase::textsender::EstimateTypingDurationMs(cps, 3), 9);
  CHECK_EQ(fluxphrase::textsender::EstimateTypingDurationMs(cps, 0), 0);
}

namespace {

int RunProbe(int argc, wchar_t* argv[]) {
  std::wstring text;
  std::wstring mode = L"clipboard";
  int delay = 3;
  bool probe_only = false;
  for (int i = 1; i < argc; ++i) {
    const std::wstring arg = argv[i];
    if (arg == L"--inject" && i + 1 < argc) {
      text = argv[++i];
    } else if (arg == L"--mode" && i + 1 < argc) {
      mode = argv[++i];
    } else if (arg == L"--delay" && i + 1 < argc) {
      delay = _wtoi(argv[++i]);
    } else if (arg == L"--probe") {
      probe_only = true;
    }
  }
  if (probe_only) {
    const ClipboardState clip = fluxphrase::textsender::ProbeClipboard();
    const TargetState target = fluxphrase::textsender::ProbeForegroundTarget();
    std::printf("PROBE captured=%d content=%d has_unicode=%d has_ansi=%d valid=%d elevated=%d "
                "secure=%d remote=%d\n",
                clip.captured ? 1 : 0, static_cast<int>(clip.content),
                clip.has_unicode ? 1 : 0, clip.has_ansi ? 1 : 0, target.valid ? 1 : 0,
                target.elevated ? 1 : 0, target.secure_desktop ? 1 : 0,
                target.remote_session ? 1 : 0);
    return 0;
  }
  if (text.empty()) {
    std::printf("ERROR missing --inject <text>\n");
    return 2;
  }
  const auto outcome = fluxphrase::textsender::SendTextToForeground(text, mode, delay);
  std::printf("RESULT ok=%d channel=%ls degraded=%d manual=%d reason=%ls elapsed_ms=%u class=%ls\n",
              outcome.ok ? 1 : 0, fluxphrase::textsender::InjectChannelName(outcome.channel),
              outcome.degraded ? 1 : 0, outcome.manual_paste ? 1 : 0,
              fluxphrase::textsender::DegradeReasonName(outcome.reason), outcome.elapsed_ms,
              outcome.target_class.c_str());
  if (outcome.ok && outcome.channel == InjectChannel::kClipboard) {
    // 剪贴板通道的还原是延后 1.5s 做的（目标应用可能还没读完剪贴板）。
    // 探针进程必须活到还原完成，否则退出时剪贴板里还留着短语。
    std::this_thread::sleep_for(std::chrono::milliseconds(2000));
  }
  return outcome.ok ? 0 : 1;
}

}  // namespace

int wmain(int argc, wchar_t* argv[]) {
  for (int i = 1; i < argc; ++i) {
    const std::wstring arg = argv[i];
    if (arg == L"--inject" || arg == L"--probe") return RunProbe(argc, argv);
  }
  int failed = 0;
  for (auto& tc : harness::Registry()) {
    harness::FailureCount() = 0;
    std::printf("[RUN ] %s\n", tc.name.c_str());
    tc.fn();
    if (harness::FailureCount() > 0) {
      ++failed;
      std::printf("[FAIL] %s (%d checks)\n", tc.name.c_str(), harness::FailureCount());
    } else {
      std::printf("[ OK ] %s\n", tc.name.c_str());
    }
  }
  std::printf("== %zu tests, %d failed ==\n", harness::Registry().size(), failed);
  return failed == 0 ? 0 : 1;
}
