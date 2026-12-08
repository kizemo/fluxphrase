# tools/m5-stability-run.ps1
# M5 长稳测试（plan v2 §8「长稳：常驻 24h 工作集增长 ≤ 5 MB」/ §10.9）。
#
# 用法：
#   # 前台跑 30 分钟（调试用）
#   pwsh -NoProfile -File tools\m5-stability-run.ps1 -Hours 0.5
#   # 脱离会话跑满 24 小时（推荐：会话结束也继续）
#   pwsh -NoProfile -File tools\m5-stability-run.ps1 -Hours 24 -Detached
#   # 提前停止：创建 <CsvPath>.stop 文件即可
#
# 判定口径：增长 = 末段样本均值 - 首段样本均值（工作集，MB），
# 末段/首段各取 60 个样本（不足则取全部），阈值 5 MB（plan §8，不得放宽）。
#
# 隔离纪律（不碰用户真实数据与已安装实例）：
#   - 数据目录 = 自造夹具目录（--data-dir），夹具 config 里 autostart=false（不改 HKCU Run）
#   - 单实例互斥体 = FLUXPHRASE_INSTANCE_NAME 覆盖
#   - 日志文件   = FLUXPHRASE_LOG_PATH 覆盖
#   - 热键用夹具专属组合，不抢用户已装的 Alt+.
#
# 活动扰动：每 ActivityEveryMinutes 分钟做一轮「唤起面板 -> 搜索 -> 隐藏」，
# 让面板创建/销毁路径反复走，才能暴露泄漏（纯静置测不出生命周期泄漏）。

param(
  [string]$ExePath = (Join-Path $PSScriptRoot '..\build\Release\FluxPhrase.exe'),
  [string]$FixtureRoot = (Join-Path $env:TEMP 'fluxphrase-m5-stability'),
  [double]$Hours = 24,
  [int]$IntervalSeconds = 60,
  [int]$PhraseCount = 5000,
  [int]$CategoryCount = 50,
  [int]$ActivityEveryMinutes = 10,
  [int]$WarmupMinutes = 3,
  [switch]$PanelVisible,
  # 扰动模式：full=热键显隐+搜索+隐藏（默认，等价旧行为）；hotkey=仅热键显隐；search=仅搜索。
  # 用途：把「每轮固定 +4.2 MB 阶跃」二分到具体子路径（交接卡 t32 §12 下一棒第一任务）。
  [ValidateSet('full','hotkey','search')][string]$PerturbMode = 'full',
  [string]$Hotkey = 'Ctrl+Alt+F9',
  [string]$CsvPath = (Join-Path $PSScriptRoot '..\reports\m5\stability-samples.csv'),
  [string]$SummaryPath = (Join-Path $PSScriptRoot '..\reports\m5\stability-summary.txt'),
  [switch]$Detached
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version 2.0

if ($Detached) {
  $logDir = Split-Path -Parent $CsvPath
  New-Item -ItemType Directory -Force -Path $logDir | Out-Null
  $out = Join-Path $logDir ('stability-run-{0}.log' -f (Get-Date -Format 'yyyyMMdd-HHmmss'))
  $args = @('-NoProfile', '-File', $PSCommandPath, '-ExePath', $ExePath, '-FixtureRoot', $FixtureRoot,
            '-Hours', "$Hours", '-IntervalSeconds', "$IntervalSeconds", '-PhraseCount', "$PhraseCount",
            '-CategoryCount', "$CategoryCount", '-ActivityEveryMinutes', "$ActivityEveryMinutes",
            '-WarmupMinutes', "$WarmupMinutes",
            '-Hotkey', $Hotkey, '-PerturbMode', $PerturbMode, '-CsvPath', $CsvPath, '-SummaryPath', $SummaryPath)
  if ($PanelVisible) { $args += '-PanelVisible' }
  $p = Start-Process -FilePath 'pwsh' -ArgumentList $args -PassThru -WindowStyle Hidden `
        -RedirectStandardOutput $out -RedirectStandardError ($out + '.err')
  Write-Host ("长稳已脱离启动：pid={0} 时长={1}h 日志={2}" -f $p.Id, $Hours, $out)
  Write-Host ("停止方法：新建文件 '{0}.stop'，或 Stop-Process -Id {1}" -f $CsvPath, $p.Id)
  exit 0
}

# ---------------------------------------------------------------- Win32 辅助（只需工作集）
Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;

public static class M5Stab {
  [StructLayout(LayoutKind.Sequential)]
  public struct PROCESS_MEMORY_COUNTERS {
    public uint cb, PageFaultCount;
    public UIntPtr PeakWorkingSetSize, WorkingSetSize;
    public UIntPtr QuotaPeakPagedPoolUsage, QuotaPagedPoolUsage;
    public UIntPtr QuotaPeakNonPagedPoolUsage, QuotaNonPagedPoolUsage;
    public UIntPtr PagefileUsage, PeakPagefileUsage;
  }
  [StructLayout(LayoutKind.Sequential)]
  public struct KEYBDINPUT { public ushort wVk, wScan; public uint dwFlags, time; public IntPtr dwExtraInfo; }
  [StructLayout(LayoutKind.Sequential)]
  public struct HARDWAREINPUT { public uint uMsg; public ushort wParamL, wParamH; }
  [StructLayout(LayoutKind.Explicit)]
  public struct InputUnion {
    [FieldOffset(0)] public M5Stab.MOUSEINPUT mi;
    [FieldOffset(0)] public KEYBDINPUT ki;
    [FieldOffset(0)] public HARDWAREINPUT hi;
  }
  [StructLayout(LayoutKind.Sequential)]
  public struct MOUSEINPUT { public int dx, dy; public uint mouseData, dwFlags, time; public IntPtr dwExtraInfo; }
  [StructLayout(LayoutKind.Sequential)]
  public struct INPUT { public uint type; public InputUnion U; }

  [DllImport("kernel32.dll", SetLastError=true)] static extern IntPtr OpenProcess(uint access, bool inherit, uint pid);
  [DllImport("kernel32.dll")] static extern bool CloseHandle(IntPtr h);
  [DllImport("psapi.dll", SetLastError=true)] static extern bool GetProcessMemoryInfo(IntPtr h, out PROCESS_MEMORY_COUNTERS c, uint cb);
  [DllImport("user32.dll", SetLastError=true)] static extern uint SendInput(uint n, INPUT[] p, int size);
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] static extern IntPtr SendMessageW(IntPtr h, uint m, IntPtr w, string l);
  [DllImport("user32.dll", EntryPoint="SendMessageW")] static extern IntPtr SendMessageIntPtr(IntPtr h, uint m, IntPtr w, IntPtr l);
  [DllImport("user32.dll")] static extern bool IsWindowVisible(IntPtr h);
  [DllImport("user32.dll")] static extern bool ShowWindow(IntPtr h, int cmd);
  [DllImport("user32.dll")] static extern bool EnumWindows(EnumProc cb, IntPtr p);
  [DllImport("user32.dll")] static extern bool EnumChildWindows(IntPtr parent, EnumProc cb, IntPtr p);
  [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] static extern int GetClassNameW(IntPtr h, StringBuilder s, int n);
  delegate bool EnumProc(IntPtr h, IntPtr p);

  public static int InputSize() { return Marshal.SizeOf(typeof(INPUT)); }

  public static long WorkingSet(int pid) {
    IntPtr h = OpenProcess(0x0400 | 0x0010, false, (uint)pid);
    PROCESS_MEMORY_COUNTERS c = new PROCESS_MEMORY_COUNTERS();
    c.cb = (uint)Marshal.SizeOf(typeof(PROCESS_MEMORY_COUNTERS));
    long ws = 0;
    if (GetProcessMemoryInfo(h, out c, c.cb)) ws = (long)c.WorkingSetSize;
    if (h != IntPtr.Zero) CloseHandle(h);
    return ws;
  }

  // SendInput 返回实际注入的事件数：屏幕锁着时（安全桌面接管输入队列）系统拒收，
  // 返回 0 且 GetLastError()==ERROR_ACCESS_DENIED(5)。调用方据此决定是否回退投递方式。
  public static int LastSendInputError = 0;

  static int Key(ushort vk, bool up) {
    INPUT[] inp = new INPUT[1];
    inp[0].type = 1;
    inp[0].U.ki.wVk = vk;
    inp[0].U.ki.dwFlags = up ? 2u : 0u;
    uint n = SendInput(1, inp, Marshal.SizeOf(typeof(INPUT)));
    if (n == 0) LastSendInputError = Marshal.GetLastWin32Error();
    return (int)n;
  }
  public static int SendCombo(int vk, bool ctrl, bool alt) {
    int sent = 0;
    if (ctrl) sent += Key(0x11, false);
    if (alt) sent += Key(0x12, false);
    sent += Key((ushort)vk, false);
    sent += Key((ushort)vk, true);
    if (alt) sent += Key(0x12, true);
    if (ctrl) sent += Key(0x11, true);
    return sent;
  }

  [DllImport("user32.dll", SetLastError=true)] static extern bool PostMessageW(IntPtr h, uint m, IntPtr w, IntPtr l);

  // 投递热键：优先真实键盘注入；被系统拒收（锁屏）时回退为直接向托盘宿主窗口投递 WM_HOTKEY。
  // TrayHost 只有在 WM_HOTKEY 且 wParam == kHotkeyId(1) 时才走热键分支（src/app/src/TrayHost.cpp）。
  // 回退口径仍走 app 内同一条分支，但**不含**「键盘事件 → 系统热键分发」这一段（读数时需标注）。
  public static string HotkeyDelivery(int pid, int vk, bool ctrl, bool alt) {
    LastSendInputError = 0;
    int sent = SendCombo(vk, ctrl, alt);
    if (sent > 0) return "sendinput";
    IntPtr tray = FindTopWindow(pid, "FluxPhraseTrayHost");
    if (tray == IntPtr.Zero) return "sendinput-rejected(no-tray-hwnd)";
    PostMessageW(tray, 0x0312, new IntPtr(1), IntPtr.Zero);
    return "wm-hotkey-post";
  }
  public static IntPtr FindTopWindow(int pid, string cls) {
    IntPtr found = IntPtr.Zero;
    EnumWindows(delegate(IntPtr h, IntPtr p) {
      uint wpid; GetWindowThreadProcessId(h, out wpid);
      if ((int)wpid != pid) return true;
      StringBuilder sb = new StringBuilder(256); GetClassNameW(h, sb, 256);
      if (sb.ToString() == cls) { found = h; return false; }
      return true;
    }, IntPtr.Zero);
    return found;
  }
  public static IntPtr FindChild(IntPtr parent, string cls) {
    IntPtr found = IntPtr.Zero;
    if (parent == IntPtr.Zero) return found;
    EnumChildWindows(parent, delegate(IntPtr h, IntPtr p) {
      StringBuilder sb = new StringBuilder(256); GetClassNameW(h, sb, 256);
      if (sb.ToString() == cls) { found = h; return false; }
      return true;
    }, IntPtr.Zero);
    return found;
  }
  public static bool Visible(IntPtr h) { return h != IntPtr.Zero && IsWindowVisible(h); }
  public static void Hide(IntPtr h) { if (h != IntPtr.Zero) ShowWindow(h, 0); }
  public static bool SetText(IntPtr h, string s) { return SendMessageW(h, 0x000C, IntPtr.Zero, s) != IntPtr.Zero; }

  // 跨进程驱动搜索：WM_SETTEXT 只改文本、不发 EN_CHANGE；
  // app 只在 WM_COMMAND(kIdSearch=2001, EN_CHANGE=768) 时才跑 OnSearchChanged。
  public static bool SetSearchText(IntPtr parent, IntPtr edit, string s) {
    SendMessageW(edit, 0x000C, IntPtr.Zero, s);
    long wp = 2001L | (768L << 16);
    SendMessageIntPtr(parent, 0x0111, new IntPtr(wp), edit);
    return true;
  }
}
'@

# ---------------------------------------------------------------- 热键解析
# 扰动必须发**夹具 config 里注册的那个组合**：全局热键是系统级唯一资源，
# 发错组合要么唤不起面板（假扰动 ⇒ 长稳测不到生命周期泄漏），要么**唤起别的实例**
# （污染别人的长稳）。旧实现写死 0x78(F9)+Ctrl+Alt，与 -Hotkey 无关 ⇒ 改为从参数解析。
function Convert-HotkeySpec {
  param([string]$Text)
  $parts = @($Text -split '\+' | ForEach-Object { $_.Trim() } | Where-Object { $_ -ne '' })
  if ($parts.Count -lt 2) { throw "热键格式无效（需形如 Ctrl+Alt+F11）：$Text" }
  $key = $parts[-1].ToUpperInvariant()
  $vk = 0
  if ($key -match '^F([0-9]{1,2})$') {
    $n = [int]$Matches[1]
    if ($n -lt 1 -or $n -gt 24) { throw "不支持的功能键：$key" }
    $vk = 0x70 + ($n - 1)
  } else {
    $code = [int][char]$key[0]
    $isLetter = ($code -ge 65 -and $code -le 90)
    $isDigit = ($code -ge 48 -and $code -le 57)
    if ($key.Length -ne 1 -or (-not $isLetter -and -not $isDigit)) { throw "暂不支持的主键：$key（仅字母/数字/F1-F24）" }
    $vk = $code
  }
  $ctrl = $false
  $alt = $false
  foreach ($m in $parts[0..($parts.Count - 2)]) {
    switch ($m.ToUpperInvariant()) {
      'CTRL' { $ctrl = $true }
      'ALT'  { $alt = $true }
      default { throw "本长稳工具只支持 Ctrl/Alt 修饰键：$m" }
    }
  }
  if (-not ($ctrl -or $alt)) { throw "全局热键必须带 Ctrl 或 Alt 修饰键：$Text" }
  return [pscustomobject]@{ Vk = $vk; Ctrl = $ctrl; Alt = $alt }
}
$hkSpec = Convert-HotkeySpec -Text $Hotkey
$script:DeliveryModes = @{}

# 一次面板生命周期扰动：唤起 -> 搜索 -> 清空 -> 隐藏。
# 热键之后必须重新枚举窗口：懒创建口径下面板 HWND 此前并不存在。
# 投递方式自适应：真实键盘注入优先；屏幕锁着（SendInput 被系统拒收，错误码 5）时
# 回退为直接向托盘宿主窗口投递 WM_HOTKEY —— 仍走 app 内同一条热键分支。
function Invoke-Perturbation {
  param($Proc, [ref]$PanelRef)
  # 扰动模式二分：hotkey 只走「热键 -> 面板显隐」；search 只走「搜索文本设置 -> 清空」；
  # full 两条都走（旧行为）。三种模式各自只暴露一条子路径，用来定位固定阶跃来自哪条路径。
  if ($PerturbMode -ne 'search') {
    $mode = [M5Stab]::HotkeyDelivery($Proc.Id, $hkSpec.Vk, $hkSpec.Ctrl, $hkSpec.Alt)
    $script:DeliveryModes[$mode] = 1 + [int]$script:DeliveryModes[$mode]
    Start-Sleep -Milliseconds 600
    $h = [M5Stab]::FindTopWindow($Proc.Id, 'FluxPhraseManagerWindow')
    if ($h -ne [IntPtr]::Zero) { $PanelRef.Value = $h }
    Start-Sleep -Milliseconds 300
  }
  if ($PerturbMode -ne 'hotkey') {
    if ($PanelRef.Value -eq [IntPtr]::Zero) {
      $PanelRef.Value = [M5Stab]::FindTopWindow($Proc.Id, 'FluxPhraseManagerWindow')
    }
    $edit = [M5Stab]::FindChild($PanelRef.Value, 'Edit')
    if ($edit -ne [IntPtr]::Zero) {
      [void][M5Stab]::SetSearchText($PanelRef.Value, $edit, 'm5probe')
      Start-Sleep -Milliseconds 400
      [void][M5Stab]::SetSearchText($PanelRef.Value, $edit, '')
      Start-Sleep -Milliseconds 400
    }
  }
  if ($PerturbMode -ne 'search') {
    [M5Stab]::Hide($PanelRef.Value)
    Start-Sleep -Milliseconds 300
  }
}

$exe = [IO.Path]::GetFullPath($ExePath)
if (-not (Test-Path $exe)) { throw "找不到被测程序：$exe" }
New-Item -ItemType Directory -Force -Path (Split-Path -Parent $CsvPath) | Out-Null
New-Item -ItemType Directory -Force -Path $FixtureRoot | Out-Null

# ---------------------------------------------------------------- 夹具
$cfg = @(
  'version: 1'
  'log_level: info'
  ("hotkey: {0}" -f $Hotkey)
  'inject_mode: clipboard'
  'sendinput_delay_ms: 3'
  'language: auto'
  'autostart: false'
  'panel_x: -1'
  'panel_y: -1'
) -join "`n"
[IO.File]::WriteAllText((Join-Path $FixtureRoot 'config.yaml'), $cfg + "`n", [Text.UTF8Encoding]::new($false))

if (-not (Test-Path (Join-Path $FixtureRoot 'phrases.yaml'))) {
  $sb = New-Object System.Text.StringBuilder
  [void]$sb.AppendLine('version: 1')
  [void]$sb.AppendLine("next_id: $($PhraseCount + $CategoryCount + 10)")
  [void]$sb.AppendLine('categories:')
  for ($c = 1; $c -le $CategoryCount; $c++) {
    [void]$sb.AppendLine("  - id: $c")
    [void]$sb.AppendLine("    name: m5cat-$c")
    [void]$sb.AppendLine('    parent_id: 0')
    [void]$sb.AppendLine("    sort: $c")
  }
  [void]$sb.AppendLine('phrases:')
  $id = $CategoryCount + 1
  for ($i = 1; $i -le $PhraseCount; $i++) {
    # 注意：算术表达式必须先在字符串外求值。写成 "category_id: (($i % $CategoryCount) + 1)"
    # 只会展开变量、留下 ((5 % 8) + 1) 这种字面量，YAML 解析失败 ⇒ 产品回退空库，
    # 长稳就变成在测「空库托盘常驻」而不是真实数据（本棒实测踩到）。
    $catId = ($i % $CategoryCount) + 1
    [void]$sb.AppendLine("  - id: $id")
    [void]$sb.AppendLine("    content: m5probe-$i phrase content $i")
    [void]$sb.AppendLine("    code: m5-$i")
    [void]$sb.AppendLine("    category_id: $catId")
    [void]$sb.AppendLine("    sort: $i")
    [void]$sb.AppendLine('    create_time: 0')
    [void]$sb.AppendLine('    update_time: 0')
    $id++
  }
  [IO.File]::WriteAllText((Join-Path $FixtureRoot 'phrases.yaml'), $sb.ToString(), [Text.UTF8Encoding]::new($false))
}

# ---------------------------------------------------------------- 启动
$tag = (Get-Date -Format 'yyyyMMdd-HHmmss') + '-p' + $PID
# tag 必须**每轮唯一**：实例名（命名互斥体）= "FluxPhraseStab$tag"，全局只有一份。
# 旧实现只用秒级时间戳 ⇒ 同一秒内启动的两轮会拿到同一个 tag ⇒ 第二个被测实例
# 静默退出（app 日志：「命名互斥体已存在（ERROR_ALREADY_EXISTS，错误码 183）」）
# ⇒ 长稳跑到 0 个样本、摘要判 INSUFFICIENT，还容易被误读成「A 版跑不起来」。
# 加 PID 后即便同一秒启动两轮也不会撞名。
# 日志按轮次分文件。固定文件名会跨轮追加，旧轮次的「解析失败」等文本会污染本轮的
# 放行校验（本棒实测误报过一次：夹具已修好、rows=5000，却因历史日志被判 BLOCKED）。
$log = Join-Path $FixtureRoot ("fluxphrase-stability-{0}.log" -f $tag)
$oldInstance = $env:FLUXPHRASE_INSTANCE_NAME
$oldLog = $env:FLUXPHRASE_LOG_PATH
$oldAutoShow = $env:FLUXPHRASE_AUTO_SHOW
$env:FLUXPHRASE_INSTANCE_NAME = "FluxPhraseStab$tag"
$env:FLUXPHRASE_LOG_PATH = $log
if ($PanelVisible) {
  $env:FLUXPHRASE_AUTO_SHOW = '1'
} else {
  # 托盘常驻口径（plan §8）：面板懒创建，不在启动时自动弹出。
  $env:FLUXPHRASE_AUTO_SHOW = '0'
}

$proc = Start-Process -FilePath $exe -ArgumentList @('--data-dir', ('"{0}"' -f $FixtureRoot)) -PassThru -WorkingDirectory $FixtureRoot
Write-Host ("长稳实例已启动 pid={0} 时长={1}h 间隔={2}s CSV={3}" -f $proc.Id, $Hours, $IntervalSeconds, $CsvPath)
Write-Host ("扰动模式={0}（full=热键显隐+搜索+隐藏 / hotkey=仅热键显隐 / search=仅搜索）" -f $PerturbMode)

$stopFile = "$CsvPath.stop"
$samples = New-Object System.Collections.ArrayList
$panel = [IntPtr]::Zero

# 预热窗口：先完整走一遍面板生命周期（创建 -> 搜索 -> 清空 -> 隐藏），再静置 WarmupMinutes。
# 目的：让「面板首次创建」的一次性内存阶跃发生在测量窗口之前，
# 否则这次跃升会被首段/末段均值差误判成泄漏增长（实测曾因此把 0.19 MB 误报成 8.46 MB）。
$phase = 'ramp'
$deadline = (Get-Date).AddHours($Hours)
Write-Host ("预热中：等待面板 HWND + 一次生命周期扰动 + 静置 {0} 分钟" -f $WarmupMinutes)
if ($PanelVisible) {
  # 「启动即显示」口径下面板 HWND 启动后即存在，等它出现即可。
  $warmupDeadline = (Get-Date).AddSeconds(90)
  while ((Get-Date) -lt $warmupDeadline -and -not $proc.HasExited) {
    $panel = [M5Stab]::FindTopWindow($proc.Id, 'FluxPhraseManagerWindow')
    if ($panel -ne [IntPtr]::Zero) { break }
    Start-Sleep -Milliseconds 500
  }
}
# 托盘常驻口径下面板是懒创建的，启动时根本没有 HWND ⇒ 不能等，直接发热键让它被创建出来。
Invoke-Perturbation -Proc $proc -PanelRef ([ref]$panel)
# 被测实例提前退出要立刻报错，不要静默跑成 0 样本 + INSUFFICIENT（本棒实测踩到：
# 同秒启动两轮 ⇒ 命名互斥体撞名 ⇒ 第二个实例退出码 0 + 错误码 183）。
if ($proc.HasExited) {
  throw ("被测实例已退出（pid={0}，退出码={1}）。先看 app 日志首行：若是「命名互斥体已存在（错误码 183）」" +
         "⇒ 同一秒内启动了多轮长稳，实例名撞名（tag 已加 PID 修复）；若是其它原因按日志定位。" -f $proc.Id, $proc.ExitCode)
}
Start-Sleep -Seconds ([Math]::Max(0, $WarmupMinutes) * 60)
$phase = 'steady'
$deadline = (Get-Date).AddHours($Hours)
$activityNext = (Get-Date).AddMinutes($ActivityEveryMinutes)

try {
  while ((Get-Date) -lt $deadline) {
    if (Test-Path $stopFile) { Write-Host '检测到 stop 文件，提前结束。'; break }
    if ($proc.HasExited) { Write-Host "被测程序意外退出（退出码 $($proc.ExitCode)）。"; break }
    if ($panel -eq [IntPtr]::Zero) {
      $panel = [M5Stab]::FindTopWindow($proc.Id, 'FluxPhraseManagerWindow')
      if ($panel -ne [IntPtr]::Zero) { [M5Stab]::Hide($panel) }
    }
    $activity = 0
    if ((Get-Date) -ge $activityNext) {
      $activityNext = (Get-Date).AddMinutes($ActivityEveryMinutes)
      # 扰动：唤起面板 -> 搜索 -> 清空 -> 隐藏，让面板生命周期反复走。
      Invoke-Perturbation -Proc $proc -PanelRef ([ref]$panel)
      $activity = 1
    }
    $wsMB = [Math]::Round(([M5Stab]::WorkingSet($proc.Id)) / 1MB, 3)
    [void]$samples.Add([pscustomobject]@{ T = (Get-Date).ToString('s'); MB = $wsMB; Act = $activity; Phase = $phase })
    Add-Content -Path $CsvPath -Value ("{0},{1},{2},{3}" -f (Get-Date).ToString('s'), $wsMB, $activity, $phase) -Encoding utf8
    Start-Sleep -Seconds $IntervalSeconds
  }
} finally {
  if (-not $proc.HasExited) { try { Stop-Process -Id $proc.Id -Force -ErrorAction SilentlyContinue } catch {} }
  $env:FLUXPHRASE_INSTANCE_NAME = $oldInstance
  $env:FLUXPHRASE_LOG_PATH = $oldLog
  $env:FLUXPHRASE_AUTO_SHOW = $oldAutoShow
}

# ---------------------------------------------------------------- 判定
# 只有稳态样本参与增长判定：爬坡样本（面板尚未创建 / 预热期）单独统计。
$steady = @($samples | Where-Object { $_.Phase -eq 'steady' })
$ramp = @($samples | Where-Object { $_.Phase -eq 'ramp' })
$vals = @($steady | ForEach-Object { $_.MB })
$rampVals = @($ramp | ForEach-Object { $_.MB })
$seg = [Math]::Min(60, [int][Math]::Floor($vals.Count / 2))
$first = if ($seg -gt 0) { [double](($vals[0..($seg - 1)] | Measure-Object -Average).Average) } else { 0 }
$last = if ($seg -gt 0) { [double](($vals[($vals.Count - $seg)..($vals.Count - 1)] | Measure-Object -Average).Average) } else { 0 }
$growth = [Math]::Round($last - $first, 3)
$steps = @()
for ($i = 1; $i -lt $vals.Count; $i++) { $steps += [Math]::Round($vals[$i] - $vals[$i - 1], 3) }
$maxStep = if ($steps.Count -gt 0) { [double](($steps | Measure-Object -Maximum).Maximum) } else { 0 }
$peak = if ($vals.Count -gt 0) { [double](($vals | Measure-Object -Maximum).Maximum) } else { 0 }
$trough = if ($vals.Count -gt 0) { [double](($vals | Measure-Object -Minimum).Minimum) } else { 0 }
$verdict = if ($vals.Count -lt 2) { 'INSUFFICIENT' } elseif ($growth -le 5.0) { 'PASS' } else { 'FAIL' }
$lastSeg = $vals.Count - $seg
$firstR = [Math]::Round($first, 3)
$lastR = [Math]::Round($last, 3)
# 鉴别力：app 日志里 hotkey_to_panel_ms 的条数 = 热键真的到达 app 的次数（扰动不是假扰动）。
# 日志可能是 UTF-16LE / 带 BOM 的 UTF-8 / 无 BOM UTF-8，按 BOM 判别后再统计。
$appHotkeyHits = 0
if (Test-Path $log) {
  $bytes = [IO.File]::ReadAllBytes($log)
  $logText = if ($bytes.Length -ge 2 -and $bytes[0] -eq 0xFF -and $bytes[1] -eq 0xFE) {
    [Text.Encoding]::Unicode.GetString($bytes)
  } elseif ($bytes.Length -ge 3 -and $bytes[0] -eq 0xEF -and $bytes[1] -eq 0xBB -and $bytes[2] -eq 0xBF) {
    [Text.Encoding]::UTF8.GetString($bytes, 3, $bytes.Length - 3)
  } else {
    [Text.Encoding]::UTF8.GetString($bytes)
  }
  $appHotkeyHits = ([regex]::Matches($logText, 'hotkey_to_panel_ms=')).Count
}
$modeText = (@($script:DeliveryModes.GetEnumerator() | Sort-Object Name | ForEach-Object { "$($_.Key)=$($_.Value)" }) -join ', ')
$summary = @(
  ("M5 长稳测试结论 {0}" -f (Get-Date -Format 'yyyy-MM-dd HH:mm:ss'))
  ("计划时长: {0} h；采样间隔: {1} s；预热: {2} min；启动即显示面板: {3}" -f $Hours, $IntervalSeconds, $WarmupMinutes, $(if ($PanelVisible) { '是' } else { '否（托盘常驻口径）' }))
  ("样本: 稳态 {0} 个 / 爬坡 {1} 个（爬坡不参与增长判定）" -f $vals.Count, $rampVals.Count)
  ("首段均值(稳态前 {0} 个): {1} MB" -f $seg, $firstR)
  ("末段均值(稳态后 {0} 个): {1} MB" -f $lastSeg, $lastR)
  ("增长: {0} MB   阈值: <= 5 MB   判定: {1}" -f $growth, $verdict)
  ("稳态峰值: {0} MB；稳态谷值: {1} MB；最大单步跃升: {2} MB" -f $peak, $trough, $maxStep)
  ("扰动次数(稳态): {0}" -f @($steady | Where-Object { $_.Act -eq 1 }).Count)
  ("扰动投递方式: {0}（sendinput=真实键盘注入；wm-hotkey-post=锁屏下回退直投 WM_HOTKEY，不含系统热键分发段）" -f $modeText)
  ("app 日志确认的热键命中数: {0}（= 热键真的到达 app 的次数；为 0 说明扰动是假扰动）" -f $appHotkeyHits)
  ("CSV: {0}" -f $CsvPath)
)
[IO.File]::WriteAllLines($SummaryPath, $summary, [Text.UTF8Encoding]::new($false))
$summary | ForEach-Object { Write-Host $_ }
if ($verdict -ne 'PASS') { exit 1 }
exit 0
