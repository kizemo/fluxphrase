# tools/m5-resource-probe.ps1
# M5 资源与性能预算实测探针（plan v2 §8 资源预算 / §10.8 验收闸门）。
#
# 用法：
#   pwsh -NoProfile -File tools\m5-resource-probe.ps1
#   pwsh -NoProfile -File tools\m5-resource-probe.ps1 -IdleSeconds 60 -SkipControl
#
# 判据（阈值全部来自 plan §8，不得在脚本里私自放宽）：
#   1 空闲常驻工作集        <= 20 MB   （托盘常驻 IdleSeconds 秒后的峰值）
#   2 面板唤起峰值工作集    <= 50 MB   （面板可见 + 搜索期间采样峰值）
#   3 热键 -> 面板可见      <= 200 ms  （以 app 计时日志为准，外部测量做交叉验证）
#   4 搜索过滤响应          <= 50 ms   （@ PhraseCount 条短语）
#   5 绿色 exe 体积         <= 10 MB
#   6 零第三方运行时         PE 导入表不得出现 VC 运行库（VCRUNTIME/MSVCP/MSVCR）
#
# 隔离纪律（不碰用户真实数据与已安装实例）：
#   - 数据目录 = 自造夹具目录（--data-dir）
#   - 单实例互斥体 = FLUXPHRASE_INSTANCE_NAME 覆盖
#   - 日志文件   = FLUXPHRASE_LOG_PATH 覆盖
#   - 夹具 config 里 autostart=false  => 不改 HKCU Run
#   - 全局热键用夹具专属组合（默认 Ctrl+Alt+F9），不抢用户已装的 Alt+.
#
# 判据鉴别力：脚本先跑「判据自检」（好/坏样本各一次，坏样本必须判红），
# 再跑真实负控（FLUXPHRASE_PERF_DELAY_MS 注入人为延迟 => 两个耗时判据必须判红）。

param(
  [string]$ExePath = (Join-Path $PSScriptRoot '..\build\Release\FluxPhrase.exe'),
  [string]$FixtureRoot = (Join-Path $env:TEMP 'fluxphrase-m5'),
  [int]$IdleSeconds = 600,
  [string]$Hotkey = 'Ctrl+Alt+F9',
  [int]$PhraseCount = 5000,
  [int]$CategoryCount = 50,
  [string]$ReportDir = (Join-Path $PSScriptRoot '..\reports\m5'),
  [switch]$SkipControl
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version 2.0

# ---------------------------------------------------------------- 阈值（plan §8）
$TH = @{
  IdleMB        = 20.0
  PanelPeakMB   = 50.0
  HotkeyMs      = 200.0
  SearchMs      = 50.0
  ExeMB         = 10.0
}
$MB = 1MB

# ---------------------------------------------------------------- Win32 辅助
Add-Type -TypeDefinition @'
using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;

public class M5Sampler {
  public Thread Worker;
  public List<long> Samples = new List<long>();
  public List<long> PrivateSamples = new List<long>();
  public volatile bool Stop = false;
  public int Pid = 0;
  public int IntervalMs = 10;

  public void Start(int pid, int intervalMs) {
    Pid = pid; IntervalMs = intervalMs; Samples = new List<long>(); PrivateSamples = new List<long>(); Stop = false;
    Worker = new Thread(Loop);
    Worker.IsBackground = true;
    Worker.Start();
  }
  void Loop() {
    IntPtr h = M5Win.OpenProcess(0x0400 | 0x0010, false, (uint)Pid); // QUERY_INFORMATION|VM_READ
    while (!Stop) {
      M5Win.PROCESS_MEMORY_COUNTERS c = new M5Win.PROCESS_MEMORY_COUNTERS();
      c.cb = (uint)Marshal.SizeOf(typeof(M5Win.PROCESS_MEMORY_COUNTERS));
      if (M5Win.GetProcessMemoryInfo(h, out c, c.cb)) {
        lock (Samples) { Samples.Add((long)c.WorkingSetSize); PrivateSamples.Add((long)c.PagefileUsage); }
      }
      Thread.Sleep(IntervalMs);
    }
    if (h != IntPtr.Zero) M5Win.CloseHandle(h);
  }
  public long[] Finish() {
    Stop = true;
    if (Worker != null) Worker.Join(5000);
    lock (Samples) { return Samples.ToArray(); }
  }
  public long[] FinishPrivate() {
    lock (Samples) { return PrivateSamples.ToArray(); }
  }
}

public static class M5Win {
  [StructLayout(LayoutKind.Sequential)]
  public struct MOUSEINPUT { public int dx, dy; public uint mouseData, dwFlags, time; public IntPtr dwExtraInfo; }
  [StructLayout(LayoutKind.Sequential)]
  public struct KEYBDINPUT { public ushort wVk, wScan; public uint dwFlags, time; public IntPtr dwExtraInfo; }
  [StructLayout(LayoutKind.Sequential)]
  public struct HARDWAREINPUT { public uint uMsg; public ushort wParamL, wParamH; }
  [StructLayout(LayoutKind.Explicit)]
  public struct InputUnion {
    [FieldOffset(0)] public MOUSEINPUT mi;
    [FieldOffset(0)] public KEYBDINPUT ki;
    [FieldOffset(0)] public HARDWAREINPUT hi;
  }
  [StructLayout(LayoutKind.Sequential)]
  public struct INPUT { public uint type; public InputUnion U; }
  [StructLayout(LayoutKind.Sequential)]
  public struct PROCESS_MEMORY_COUNTERS {
    public uint cb, PageFaultCount;
    public UIntPtr PeakWorkingSetSize, WorkingSetSize;
    public UIntPtr QuotaPeakPagedPoolUsage, QuotaPagedPoolUsage;
    public UIntPtr QuotaPeakNonPagedPoolUsage, QuotaNonPagedPoolUsage;
    public UIntPtr PagefileUsage, PeakPagefileUsage;
  }

  [DllImport("kernel32.dll", SetLastError=true)] public static extern IntPtr OpenProcess(uint access, bool inherit, uint pid);
  [DllImport("kernel32.dll")] public static extern bool CloseHandle(IntPtr h);
  [DllImport("psapi.dll", SetLastError=true)] public static extern bool GetProcessMemoryInfo(IntPtr h, out PROCESS_MEMORY_COUNTERS c, uint cb);
  [DllImport("user32.dll", SetLastError=true)] static extern uint SendInput(uint n, INPUT[] p, int size);
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] static extern IntPtr SendMessageW(IntPtr h, uint m, IntPtr w, string l);
  [DllImport("user32.dll", EntryPoint="SendMessageW")] static extern IntPtr SendMessageIntPtr(IntPtr h, uint m, IntPtr w, IntPtr l);
  [DllImport("user32.dll", SetLastError=true)] static extern bool PostMessageW(IntPtr h, uint m, IntPtr w, IntPtr l);
  [DllImport("user32.dll")] static extern bool IsWindowVisible(IntPtr h);
  [DllImport("user32.dll")] static extern bool ShowWindow(IntPtr h, int cmd);
  [DllImport("user32.dll")] static extern bool EnumWindows(EnumProc cb, IntPtr p);
  [DllImport("user32.dll")] static extern bool EnumChildWindows(IntPtr parent, EnumProc cb, IntPtr p);
  [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] static extern int GetClassNameW(IntPtr h, StringBuilder s, int n);
  [DllImport("kernel32.dll")] static extern uint GetTickCount();
  delegate bool EnumProc(IntPtr h, IntPtr p);

  public static int InputSize() { return Marshal.SizeOf(typeof(INPUT)); }

  // 上一次热键投递方式：sendinput=真实键盘注入；wm-hotkey-post=注入被拒收后的回退投递。
  public static string LastDeliveryMode = "";
  // SendInput 被拒收时的 Win32 错误码（5 = ERROR_ACCESS_DENIED，锁屏/安全桌面时出现）。
  public static int LastSendInputError = 0;

  // SendInput 返回实际注入的事件数：锁屏（安全桌面接管输入）时系统拒收，返回 0 且
  // GetLastError()==ERROR_ACCESS_DENIED(5)。调用方据此判断是否需要回退投递方式。
  static int Key(ushort vk, bool up) {
    INPUT[] inp = new INPUT[1];
    inp[0].type = 1; // INPUT_KEYBOARD
    inp[0].U.ki.wVk = vk;
    inp[0].U.ki.wScan = 0;
    inp[0].U.ki.dwFlags = up ? 2u : 0u; // KEYEVENTF_KEYUP
    inp[0].U.ki.time = 0;
    inp[0].U.ki.dwExtraInfo = IntPtr.Zero;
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
  public static void Hide(IntPtr h) { if (h != IntPtr.Zero) ShowWindow(h, 0); } // SW_HIDE
  public static bool SetText(IntPtr h, string s) { return SendMessageW(h, 0x000C, IntPtr.Zero, s) != IntPtr.Zero; }

  // 跨进程驱动搜索：WM_SETTEXT 只改文本、不发 EN_CHANGE（程序化改文本不发通知），
  // app 侧只在 WM_COMMAND(LOWORD=kIdSearch(2001), HIWORD=EN_CHANGE) 时才跑 OnSearchChanged。
  // 所以：先设文本，再向父窗口发 WM_COMMAND(MAKEWPARAM(2001, EN_CHANGE=0x300))。
  // SendMessage 是同步的 ⇒ 返回时 app 的过滤+列表重建已完成，探针可立刻读日志。
  public static bool SetSearchText(IntPtr parent, IntPtr edit, string s) {
    SendMessageW(edit, 0x000C, IntPtr.Zero, s); // WM_SETTEXT
    long wp = 2001L | (768L << 16); // MAKEWPARAM(kIdSearch, EN_CHANGE)
    SendMessageIntPtr(parent, 0x0111, new IntPtr(wp), edit); // WM_COMMAND
    return true;
  }

  // 发热键并等待目标窗口可见；返回耗时 ms（-1 超时）。
  // 面板是懒创建的：必须先发热键、再等窗口出现并可见；
  // 反过来（先等窗口出现再发热键）在懒创建口径下会死等。
  //
  // 投递方式自适应：
  //   1) 首选真实键盘注入 SendInput（走系统级 RegisterHotKey 链路，端到端最真实）。
  //   2) 屏幕锁着时系统会拒收注入（SendInput 返回 0、错误码 5 = ERROR_ACCESS_DENIED，
  //      输入队列被安全桌面接管），此时回退为向托盘宿主窗口直接 PostMessage(WM_HOTKEY)，
  //      仍走 app 内同一条 WM_HOTKEY 分支（→ on_toggle_manager_ → ToggleVisible），
  //      但**不含**「键盘事件 → 系统热键分发」这一段，测量口径需在报告中标注。
  public static long HotkeyToVisible(int pid, string cls, int vk, bool ctrl, bool alt, int timeoutMs) {
    uint t0 = GetTickCount();
    LastDeliveryMode = "";
    LastSendInputError = 0;
    int sent = SendCombo(vk, ctrl, alt);
    if (sent > 0) {
      LastDeliveryMode = "sendinput";
    } else {
      // 注入被拒（锁屏/安全桌面）：回退为直接投递 WM_HOTKEY。
      IntPtr tray = FindTopWindow(pid, "FluxPhraseTrayHost");
      if (tray == IntPtr.Zero) {
        LastDeliveryMode = "sendinput-rejected(no-tray-hwnd)";
      } else {
        // TrayHost: WM_HOTKEY 且 wParam == kHotkeyId(1) 才走热键分支。
        PostMessageW(tray, 0x0312, new IntPtr(1), IntPtr.Zero);
        LastDeliveryMode = "wm-hotkey-post";
      }
    }
    while ((GetTickCount() - t0) < (uint)timeoutMs) {
      IntPtr w = FindTopWindow(pid, cls);
      if (w != IntPtr.Zero && IsWindowVisible(w)) return (long)(GetTickCount() - t0);
      Thread.Sleep(5);
    }
    return -1;
  }

  public static long WorkingSet(int pid) { return MemInfo(pid, 0); }

  // 私有提交量（PagefileUsage=Private Usage）：与工作集不同，
  // 工作集含共享页、也含「已释放但仍驻留」的页，两者比值能定位内存构成。
  public static long PrivateBytes(int pid) { return MemInfo(pid, 1); }

  static long MemInfo(int pid, int which) {
    IntPtr h = OpenProcess(0x0400 | 0x0010, false, (uint)pid);
    PROCESS_MEMORY_COUNTERS c = new PROCESS_MEMORY_COUNTERS();
    c.cb = (uint)Marshal.SizeOf(typeof(PROCESS_MEMORY_COUNTERS));
    long v = 0;
    if (GetProcessMemoryInfo(h, out c, c.cb)) v = which == 0 ? (long)c.WorkingSetSize : (long)c.PagefileUsage;
    if (h != IntPtr.Zero) CloseHandle(h);
    return v;
  }
}
'@

# ---------------------------------------------------------------- 判据（含鉴别力自检）
$script:Results = New-Object System.Collections.ArrayList

function Add-Result {
  param([string]$Name, [string]$Verdict, [double]$Value, [string]$Limit, [string]$Note)
  [void]$script:Results.Add([pscustomobject]@{
    Name = $Name; Verdict = $Verdict; Value = $Value; Limit = $Limit; Note = $Note
  })
  $mark = if ($Verdict -eq 'PASS') { 'PASS' } else { 'FAIL' }
  Write-Host ("[{0}] {1}  value={2}  limit={3}  {4}" -f $mark, $Name, $Value, $Limit, $Note)
}

# 记录一条判据结果：不返回任何管道输出，避免污染调用方的返回值。
function Add-Judge {
  param([string]$Name, [double]$Value, [double]$Threshold, [string]$Unit, [string]$Note = '')
  $ok = $Value -le $Threshold
  Add-Result -Name $Name -Verdict $(if ($ok) { 'PASS' } else { 'FAIL' }) -Value $Value `
            -Limit ("<= {0} {1}" -f $Threshold, $Unit) -Note $Note
}

# 「预期判红」条目：判据自检的坏样本、负控条目，它们本来就必须是 FAIL，
# 不能算进 failed checks（否则自检会把自己判成整体失败）。
# 只保留 SELF-judge-discriminates / NEG-control-discriminates 作为真实断言。
function Test-ExpectedFail {
  param([string]$Name)
  return ($Name -match '^SELF-(good|bad)-') -or
         ($Name -match '^NEG-(hotkey-to-panel|search-filter-response) ')
}

# 纯比较：返回 $true/$false，供负控判断「判据有没有判红」。
function Test-Threshold {
  param([double]$Value, [double]$Threshold)
  return ($Value -le $Threshold)
}

Write-Host '== 判据自检（好样本必须 PASS、坏样本必须 FAIL）=='
$selfOk = $true
$selfCases = @(
  @{ n = 'SELF-good-hotkey'; v = 120.0; t = $TH.HotkeyMs; u = 'ms'; good = $true }
  @{ n = 'SELF-bad-hotkey'; v = 320.0; t = $TH.HotkeyMs; u = 'ms'; good = $false }
  @{ n = 'SELF-good-search'; v = 18.0; t = $TH.SearchMs; u = 'ms'; good = $true }
  @{ n = 'SELF-bad-search'; v = 140.0; t = $TH.SearchMs; u = 'ms'; good = $false }
  @{ n = 'SELF-good-idle'; v = 12.5; t = $TH.IdleMB; u = 'MB'; good = $true }
  @{ n = 'SELF-bad-idle'; v = 33.0; t = $TH.IdleMB; u = 'MB'; good = $false }
)
foreach ($c in $selfCases) {
  Add-Judge -Name $c.n -Value $c.v -Threshold $c.t -Unit $c.u -Note '判据自检样本'
  $passed = Test-Threshold $c.v $c.t
  if ($passed -ne $c.good) { $selfOk = $false }
}
Add-Result -Name 'SELF-judge-discriminates' -Verdict $(if ($selfOk) { 'PASS' } else { 'FAIL' }) `
          -Value 0 -Limit '判据能判红' -Note '好/坏样本各一次'

# ---------------------------------------------------------------- 夹具
function New-Fixture {
  param([string]$Dir, [int]$Phrases, [int]$Cats, [string]$HotkeyText)
  if (Test-Path $Dir) { Remove-Item -Recurse -Force $Dir }
  New-Item -ItemType Directory -Force -Path $Dir | Out-Null
  $cfg = @(
    'version: 1'
    'log_level: info'
    ("hotkey: {0}" -f $HotkeyText)
    'inject_mode: clipboard'
    'sendinput_delay_ms: 3'
    'language: auto'
    'autostart: false'
    'panel_x: -1'
    'panel_y: -1'
  ) -join "`n"
  [IO.File]::WriteAllText((Join-Path $Dir 'config.yaml'), $cfg + "`n", [Text.UTF8Encoding]::new($false))

  $sb = New-Object System.Text.StringBuilder
  [void]$sb.AppendLine('version: 1')
  [void]$sb.AppendLine("next_id: $($Phrases + $Cats + 10)")
  [void]$sb.AppendLine('categories:')
  for ($c = 1; $c -le $Cats; $c++) {
    [void]$sb.AppendLine("  - id: $c")
    [void]$sb.AppendLine("    name: m5cat-$c")
    [void]$sb.AppendLine('    parent_id: 0')
    [void]$sb.AppendLine("    sort: $c")
  }
  [void]$sb.AppendLine('phrases:')
  $id = $Cats + 1
  for ($i = 1; $i -le $Phrases; $i++) {
    $cat = ($i % $Cats) + 1
    $content = if ($i % 10 -eq 0) { "m5probe-$i phrase content $i" } else { "filler-$i filler content $i" }
    [void]$sb.AppendLine("  - id: $id")
    [void]$sb.AppendLine("    content: $content")
    [void]$sb.AppendLine("    code: m5-$i")
    [void]$sb.AppendLine("    category_id: $cat")
    [void]$sb.AppendLine("    sort: $i")
    [void]$sb.AppendLine('    create_time: 0')
    [void]$sb.AppendLine('    update_time: 0')
    $id++
  }
  [IO.File]::WriteAllText((Join-Path $Dir 'phrases.yaml'), $sb.ToString(), [Text.UTF8Encoding]::new($false))
  Write-Host ("== 夹具已生成：{0} 条短语 / {1} 个分类 -> {2}" -f $Phrases, $Cats, $Dir)
}

function Read-LogText {
  param([string]$Path)
  if (-not (Test-Path $Path)) { return '' }
  $bytes = [IO.File]::ReadAllBytes($Path)
  if ($bytes.Length -eq 0) { return '' }
  if ($bytes.Length -ge 2 -and $bytes[0] -eq 0xFF -and $bytes[1] -eq 0xFE) {
    return [Text.Encoding]::Unicode.GetString($bytes)
  }
  if ($bytes.Length -ge 3 -and $bytes[0] -eq 0xEF -and $bytes[1] -eq 0xBB -and $bytes[2] -eq 0xBF) {
    return [Text.Encoding]::UTF8.GetString($bytes, 3, $bytes.Length - 3)
  }
  return [Text.Encoding]::UTF8.GetString($bytes)
}

function Get-PerfValues {
  param([string]$Path, [string]$Tag)
  $text = Read-LogText $Path
  $vals = @()
  foreach ($line in ($text -split "`r?`n")) {
    if ($line -match [regex]::Escape($Tag) + '=([0-9.]+)') { $vals += [double]$Matches[1] }
  }
  return ,$vals
}

function Get-PerfHits {
  param([string]$Path)
  $text = Read-LogText $Path
  $vals = @()
  foreach ($line in ($text -split "`r?`n")) {
    if ($line -match 'search_filter_ms=([0-9.]+)\s+hits=([0-9]+)') { $vals += [int]$Matches[2] }
  }
  return ,$vals
}

# 等待 perf 日志行出现（日志有缓冲，固定 sleep 会读空）。超时返回 -1。
# 注意：Get-PerfValues 用 `return ,$vals` 返回数组本身，调用处不能再套 @()
# （@() 包住单个数组对象会得到「嵌套数组」，索引会拿到数组而不是元素）。
function Wait-PerfValue {
  param([string]$Path, [string]$Tag, [int]$TimeoutMs = 8000)
  $deadline = (Get-Date).AddMilliseconds($TimeoutMs)
  while ((Get-Date) -lt $deadline) {
    $v = Get-PerfValues -Path $Path -Tag $Tag
    if ($v.Count -gt 0) { return [double]$v[$v.Count - 1] }
    Start-Sleep -Milliseconds 150
  }
  return -1.0
}

# 等待至少 $MinCount 条 perf 日志行；超时返回已有全部。
function Wait-PerfValues {
  param([string]$Path, [string]$Tag, [int]$TimeoutMs = 8000, [int]$MinCount = 1)
  $deadline = (Get-Date).AddMilliseconds($TimeoutMs)
  $v = @()
  while ((Get-Date) -lt $deadline) {
    $v = Get-PerfValues -Path $Path -Tag $Tag
    if ($v.Count -ge $MinCount) { return ,$v }
    Start-Sleep -Milliseconds 150
  }
  return ,$v
}

# ---------------------------------------------------------------- PE 导入表
function Get-PeImports {
  param([string]$Path)
  $b = [IO.File]::ReadAllBytes($Path)
  $pe = [BitConverter]::ToInt32($b, 0x3C)
  $opt = $pe + 24
  $magic = [BitConverter]::ToUInt16($b, $opt)
  $is64 = ($magic -eq 0x20B)
  $dirOff = if ($is64) { $opt + 112 } else { $opt + 96 }
  $importRva = [BitConverter]::ToUInt32($b, $dirOff + 8)
  if ($importRva -eq 0) { return @() }
  $numSections = [BitConverter]::ToUInt16($b, $pe + 6)
  $sizeOpt = [BitConverter]::ToUInt16($b, $pe + 20)
  $secOff = $pe + 24 + $sizeOpt
  $secs = @()
  for ($i = 0; $i -lt $numSections; $i++) {
    $o = $secOff + 40 * $i
    $secs += [pscustomobject]@{
      VAddr = [BitConverter]::ToUInt32($b, $o + 12)
      VSize = [BitConverter]::ToUInt32($b, $o + 8)
      RawPtr = [BitConverter]::ToUInt32($b, $o + 20)
      RawSize = [BitConverter]::ToUInt32($b, $o + 16)
    }
  }
  $toOff = {
    param([uint32]$rva)
    foreach ($s in $secs) {
      $span = [Math]::Max([uint32]$s.VSize, [uint32]$s.RawSize)
      if ($rva -ge $s.VAddr -and $rva -lt ($s.VAddr + $span)) { return [int]($s.RawPtr + ($rva - $s.VAddr)) }
    }
    return -1
  }
  $names = @()
  $off = & $toOff $importRva
  $guard = 0
  while ($off -ge 0 -and $guard -lt 256) {
    $guard++
    $nameRva = [BitConverter]::ToUInt32($b, $off + 12)
    if ($nameRva -eq 0) { break }
    $no = & $toOff $nameRva
    if ($no -lt 0) { break }
    $end = $no
    while ($end -lt $b.Length -and $b[$end] -ne 0) { $end++ }
    $names += [Text.Encoding]::ASCII.GetString($b, $no, $end - $no)
    $off += 20
  }
  return $names
}

# ---------------------------------------------------------------- 主流程
$exe = [IO.Path]::GetFullPath($ExePath)
if (-not (Test-Path $exe)) { throw "找不到被测程序：$exe" }
New-Item -ItemType Directory -Force -Path $ReportDir | Out-Null

$inputSize = [M5Win]::InputSize()
Write-Host "== SendInput INPUT 结构体大小 = $inputSize （x64 必须是 40）=="

$tag = (Get-Date -Format 'yyyyMMdd-HHmmss')

# 热键必须与夹具 config 里注册的组合**完全一致**：全局热键是系统级唯一资源，
# 组合被别的进程占用时 RegisterHotKey 直接失败，脚本发的按键唤不起面板，探针会假失败。
# 这里从 -Hotkey 文本解析出 vk/修饰键，不再写死 F9（写死会让 -Hotkey 参数形同虚设，
# 也就无法与并行运行的其它实例用不同组合隔离）。
function Convert-HotkeySpec {
  param([string]$Text)
  $parts = @($Text -split '\+' | ForEach-Object { $_.Trim() } | Where-Object { $_ -ne '' })
  if ($parts.Count -lt 2) { throw "热键格式无效（需形如 Ctrl+Alt+F10）：$Text" }
  $key = $parts[-1].ToUpperInvariant()
  $vk = 0
  if ($key -match '^F([0-9]{1,2})$') {
    $n = [int]$Matches[1]
    if ($n -lt 1 -or $n -gt 24) { throw "不支持的功能键：$key" }
    $vk = 0x70 + ($n - 1)   # VK_F1 = 0x70
  } else {
    $code = [int][char]$key[0]
    $isLetter = ($code -ge 65 -and $code -le 90)
    $isDigit = ($code -ge 48 -and $code -le 57)
    if ($key.Length -ne 1 -or (-not $isLetter -and -not $isDigit)) {
      throw "暂不支持的主键：$key（仅字母/数字/F1-F24）"
    }
    $vk = $code
  }
  $ctrl = $false
  $alt = $false
  foreach ($m in $parts[0..($parts.Count - 2)]) {
    switch ($m.ToUpperInvariant()) {
      'CTRL'  { $ctrl = $true }
      'ALT'   { $alt = $true }
      default { throw "本探针只支持 Ctrl/Alt 修饰键（Shift/Win 会让投递的按键与注册不一致）：$m" }
    }
  }
  if (-not ($ctrl -or $alt)) { throw "全局热键必须带 Ctrl 或 Alt 修饰键：$Text" }
  return [pscustomobject]@{ Vk = $vk; Ctrl = $ctrl; Alt = $alt }
}

$hotkeySpec = Convert-HotkeySpec -Text $Hotkey
$vk = $hotkeySpec.Vk
$ctrl = $hotkeySpec.Ctrl
$alt = $hotkeySpec.Alt

function Invoke-Scenario {
  param(
    [string]$Name,
    [int]$Phrases,
    [int]$IdleSec,
    [int]$PerfDelayMs,
    [switch]$Measure,
    [switch]$AutoShow
  )
  $dir = Join-Path $FixtureRoot ("run-{0}-{1}" -f $Name, $tag)
  $log = Join-Path $dir 'fluxphrase-m5.log'
  New-Fixture -Dir $dir -Phrases $Phrases -Cats $CategoryCount -HotkeyText $Hotkey

  $oldInstance = $env:FLUXPHRASE_INSTANCE_NAME
  $oldLog = $env:FLUXPHRASE_LOG_PATH
  $oldDelay = $env:FLUXPHRASE_PERF_DELAY_MS
  $oldAutoShow = $env:FLUXPHRASE_AUTO_SHOW
  $env:FLUXPHRASE_INSTANCE_NAME = "FluxPhraseM5$tag"
  $env:FLUXPHRASE_LOG_PATH = $log
  if ($PerfDelayMs -gt 0) { $env:FLUXPHRASE_PERF_DELAY_MS = "$PerfDelayMs" } else { $env:FLUXPHRASE_PERF_DELAY_MS = $null }
  # AutoShow=off => 面板不自动创建，测「托盘常驻」口径（生产口径：面板懒创建）。
  if ($AutoShow) { $env:FLUXPHRASE_AUTO_SHOW = $null } else { $env:FLUXPHRASE_AUTO_SHOW = '0' }

  $proc = $null
  try {
    $proc = Start-Process -FilePath $exe -ArgumentList @('--data-dir', ('"{0}"' -f $dir)) -PassThru -WorkingDirectory $dir
    $panel = [IntPtr]::Zero
    if ($AutoShow) {
      $deadline = (Get-Date).AddSeconds(60)
      while ((Get-Date) -lt $deadline) {
        if ($proc.HasExited) { throw "被测程序提前退出（退出码 $($proc.ExitCode)）：单实例互斥体冲突？" }
        $panel = [M5Win]::FindTopWindow($proc.Id, 'FluxPhraseManagerWindow')
        if ($panel -ne [IntPtr]::Zero -and [M5Win]::Visible($panel)) { break }
        Start-Sleep -Milliseconds 100
      }
      if ($panel -eq [IntPtr]::Zero) { throw '未找到管理器窗口（FluxPhraseManagerWindow）' }
      # 面板先藏起来：后续热键才是「唤起」而不是「切换」。
      [M5Win]::Hide($panel)
      Start-Sleep -Milliseconds 500
    } else {
      # 托盘常驻口径：面板此时尚未创建（与生产一致，面板是懒创建的）。
      Start-Sleep -Seconds 3
      if ($proc.HasExited) { throw "被测程序提前退出（退出码 $($proc.ExitCode)）" }
    }
    Write-Host "== [$Name] 实例已启动 pid=$($proc.Id) 夹具=$dir autoShow=$AutoShow"

    $out = [ordered]@{ Name = $Name; Pid = $proc.Id; Fixture = $dir; Log = $log }

    if ($Measure) {
      # ---- 阶段 A：托盘常驻工作集（面板尚未创建，= 生产口径）----
      $samples = [int][Math]::Max(2, [Math]::Floor($IdleSec / 5))
      $ws = @()
      $pv = @()
      for ($i = 0; $i -lt $samples; $i++) {
        $ws += [M5Win]::WorkingSet($proc.Id)
        $pv += [M5Win]::PrivateBytes($proc.Id)
        if ($i -lt $samples - 1) { Start-Sleep -Seconds 5 }
      }
      $wsMB = @($ws | ForEach-Object { [Math]::Round($_ / $MB, 2) })
      $pvMB = @($pv | ForEach-Object { [Math]::Round($_ / $MB, 2) })
      $out['IdleSamplesMB'] = $wsMB
      $out['IdlePrivateMB'] = $pvMB
      $idleMax = [double](($wsMB | Measure-Object -Maximum).Maximum)
      $idleAvg = [double](($wsMB | Measure-Object -Average).Average)
      $idleMin = [double](($wsMB | Measure-Object -Minimum).Minimum)
      $privMax = [double](($pvMB | Measure-Object -Maximum).Maximum)
      $privAvg = [double](($pvMB | Measure-Object -Average).Average)
      $out['TrayIdleMinMB'] = [Math]::Round($idleMin, 2)
      $out['TrayIdlePrivateMaxMB'] = [Math]::Round($privMax, 2)
      Add-Judge -Name ("tray-idle-working-set-max ({0}s idle, {1} phrases, panel not created)" -f $IdleSec, $Phrases) `
                -Value $idleMax -Threshold $TH.IdleMB -Unit 'MB' `
                -Note ("avg={0} MB；min={1} MB；样本数={2}；私有提交 avg={3} MB max={4} MB" -f [Math]::Round($idleAvg, 2), [Math]::Round($idleMin, 2), $wsMB.Count, [Math]::Round($privAvg, 2), [Math]::Round($privMax, 2))

      # ---- 阶段 B：热键唤起面板（面板此刻才被创建）----
      # 采样器先起：面板创建瞬间的内存尖峰也必须计入峰值。
      $sampler = New-Object M5Sampler
      $sampler.Start($proc.Id, 10)
      Start-Sleep -Milliseconds 200
      $ext = [M5Win]::HotkeyToVisible($proc.Id, 'FluxPhraseManagerWindow', $vk, $ctrl, $alt, 10000)
      $delivery = [M5Win]::LastDeliveryMode
      $injectErr = [M5Win]::LastSendInputError
      $panel = [M5Win]::FindTopWindow($proc.Id, 'FluxPhraseManagerWindow')
      if ($panel -eq [IntPtr]::Zero) {
        throw ("热键后面板窗口未创建（投递方式={0}；SendInput 错误码={1}；外部测量={2} ms）" -f $delivery, $injectErr, $ext)
      }
      $appMs = Wait-PerfValue -Path $log -Tag 'hotkey_to_panel_ms' -TimeoutMs 10000
      $out['HotkeyExternalMs'] = $ext
      $out['HotkeyDeliveryMode'] = $delivery
      $out['HotkeySendInputError'] = $injectErr
      $out['HotkeyAppMs'] = $appMs
      $deliveryNote = if ($delivery -eq 'sendinput') {
        '投递=SendInput 真实键盘注入（端到端，含系统热键分发段）'
      } elseif ($delivery -eq 'wm-hotkey-post') {
        '投递=PostMessage(WM_HOTKEY) 回退（**不含**「键盘事件→系统热键分发」段；SendInput 被拒，错误码={0}）' -f $injectErr
      } else {
        '投递={0}（SendInput 错误码={1}）' -f $delivery, $injectErr
      }
      if ($appMs -ge 0) {
        Add-Judge -Name ("hotkey-to-panel (app log, {0} phrases)" -f $Phrases) `
                  -Value $appMs -Threshold $TH.HotkeyMs -Unit 'ms' `
                  -Note ("外部测量={0} ms（含按键投递+轮询）；{1}" -f $ext, $deliveryNote)
      } else {
        Add-Result -Name ("hotkey-to-panel (app log, {0} phrases)" -f $Phrases) -Verdict 'FAIL' -Value -1 `
                  -Limit ("<= {0} ms" -f $TH.HotkeyMs) -Note '未读到 [perf] hotkey_to_panel_ms'
      }

      # ---- 阶段 C：搜索过滤响应 ----
      $edit = [M5Win]::FindChild($panel, 'Edit')
      if ($edit -eq [IntPtr]::Zero) { throw '未找到搜索框（Edit 子控件）' }
      # 归因用：短语库加载耗时（启动期日志）、列表重建耗时（面板创建 + 每次搜索后各记一条）。
      $libLoad = Get-PerfValues -Path $log -Tag 'lib_load_ms'
      $listBuild = Get-PerfValues -Path $log -Tag 'list_build_ms'
      $out['LibLoadMs'] = $(if ($libLoad.Count -gt 0) { [double]$libLoad[0] } else { -1 })
      $out['ListBuildMaxMs'] = $(if ($listBuild.Count -gt 0) { [double](($listBuild | Measure-Object -Maximum).Maximum) } else { -1 })
      $out['ListBuildCount'] = $listBuild.Count
      # 参与闸门的搜索查询：非空词（真实搜索场景）。
      # 跨进程驱动：WM_SETTEXT 只改文本、不发 EN_CHANGE，必须再向父窗口发
      # WM_COMMAND(MAKEWPARAM(kIdSearch=2001, EN_CHANGE=768))，app 才会跑 OnSearchChanged。
      foreach ($q in @('m5probe', 'm5', 'probe', 'zzz')) {
        [void][M5Win]::SetSearchText($panel, $edit, $q)
        Start-Sleep -Milliseconds 250
      }
      $flt = Wait-PerfValues -Path $log -Tag 'search_filter_ms' -TimeoutMs 8000 -MinCount 4
      $hits = Get-PerfHits -Path $log
      # 判别：末位查询 'zzz' 命中必须为 0；若仍等于总数 ⇒ 文本没送进 app（驱动失败）。
      $lastHits = if ($hits.Count -gt 0) { [int]$hits[$hits.Count - 1] } else { -1 }
      $out['SearchLastHits'] = $lastHits
      $appliedFlag = if ($lastHits -eq 0) { 0 } else { 1 }
      Add-Judge -Name ("search-text-reaches-app ({0} phrases)" -f $Phrases) `
                -Value ([double]$appliedFlag) -Threshold 0 -Unit 'flag(0=applied)' `
                -Note ("末位查询 zzz 命中={0}（应为 0；等于总数说明跨进程驱动失败）" -f $lastHits)
      # 清空搜索词 = 列表全量重建（不是「搜索过滤响应」），单独记录、不参与闸门。
      [void][M5Win]::SetSearchText($panel, $edit, '')
      Start-Sleep -Milliseconds 800
      $all = Get-PerfValues -Path $log -Tag 'search_filter_ms'
      $fullRebuildMs = if ($all.Count -gt $flt.Count) { [double]$all[$all.Count - 1] } else { -1 }
      $peakSamples = $sampler.Finish()
      $peakPrivSamples = $sampler.FinishPrivate()
      $peak = if ($peakSamples.Count -gt 0) {
        ([double](($peakSamples | Measure-Object -Maximum).Maximum)) / $MB
      } else { 0 }
      $peakPriv = if ($peakPrivSamples.Count -gt 0) {
        ([double](($peakPrivSamples | Measure-Object -Maximum).Maximum)) / $MB
      } else { 0 }
      $out['PanelPeakMB'] = $peak
      $out['PanelPeakPrivateMB'] = [Math]::Round($peakPriv, 2)
      $out['PanelSampleCount'] = $peakSamples.Count
      $out['FullListRebuildMs'] = $fullRebuildMs
      Add-Judge -Name ("panel-peak-working-set ({0} phrases)" -f $Phrases) `
                -Value $peak -Threshold $TH.PanelPeakMB -Unit 'MB' `
                -Note ("采样数={0}；峰值时私有提交={1} MB" -f $peakSamples.Count, [Math]::Round($peakPriv, 2))

      $out['SearchFilterMs'] = $flt
      $out['SearchHits'] = $hits
      if ($flt.Count -gt 0) {
        $fmax = [double](($flt | Measure-Object -Maximum).Maximum)
        $favg = [double](($flt | Measure-Object -Average).Average)
        Add-Judge -Name ("search-filter-response ({0} phrases)" -f $Phrases) `
                  -Value $fmax -Threshold $TH.SearchMs -Unit 'ms' `
                  -Note ("avg={0} ms；次数={1}；命中={2}；全量重建={3} ms（不参与闸门）" -f [Math]::Round($favg, 2), $flt.Count, ($hits -join ','), $fullRebuildMs)
      } else {
        Add-Result -Name ("search-filter-response ({0} phrases)" -f $Phrases) -Verdict 'FAIL' -Value -1 `
                  -Limit ("<= {0} ms" -f $TH.SearchMs) -Note '未读到 [perf] search_filter_ms'
      }
    } else {
      # 负控：注入人为延迟后，两条耗时判据必须判红。
      $ext = [M5Win]::HotkeyToVisible($proc.Id, 'FluxPhraseManagerWindow', $vk, $ctrl, $alt, 10000)
      $appMs = Wait-PerfValue -Path $log -Tag 'hotkey_to_panel_ms' -TimeoutMs 10000
      $edit = [M5Win]::FindChild($panel, 'Edit')
      if ($edit -ne [IntPtr]::Zero) { [void][M5Win]::SetSearchText($panel, $edit, 'm5probe') }
      $flt = Wait-PerfValues -Path $log -Tag 'search_filter_ms' -TimeoutMs 8000 -MinCount 1
      $out['HotkeyExternalMs'] = $ext
      $out['HotkeyDeliveryMode'] = [M5Win]::LastDeliveryMode
      $out['HotkeySendInputError'] = [M5Win]::LastSendInputError
      $out['HotkeyAppMs'] = $appMs
      $out['SearchFilterMs'] = $flt
      $out['PerfDelayMs'] = $PerfDelayMs
      Add-Judge -Name ("NEG-hotkey-to-panel (delay={0}ms)" -f $PerfDelayMs) `
                -Value $appMs -Threshold $TH.HotkeyMs -Unit 'ms' -Note '负控：必须判红'
      $hotRed = -not (Test-Threshold $appMs $TH.HotkeyMs)
      $fltRed = $false
      if ($flt.Count -gt 0) {
        $fmax = [double](($flt | Measure-Object -Maximum).Maximum)
        Add-Judge -Name ("NEG-search-filter-response (delay={0}ms)" -f $PerfDelayMs) `
                  -Value $fmax -Threshold $TH.SearchMs -Unit 'ms' -Note '负控：必须判红'
        $fltRed = -not (Test-Threshold $fmax $TH.SearchMs)
      }
      Add-Result -Name ("NEG-control-discriminates ({0}ms)" -f $PerfDelayMs) `
                -Verdict $(if ($hotRed -and $fltRed) { 'PASS' } else { 'FAIL' }) -Value 0 `
                -Limit '两条耗时判据都判红' -Note ("hotkey红={0} search红={1}" -f $hotRed, $fltRed)
    }
    return $out
  } finally {
    if ($proc -ne $null -and -not $proc.HasExited) {
      try { Stop-Process -Id $proc.Id -Force -ErrorAction SilentlyContinue } catch {}
    }
    $env:FLUXPHRASE_INSTANCE_NAME = $oldInstance
    $env:FLUXPHRASE_LOG_PATH = $oldLog
    $env:FLUXPHRASE_PERF_DELAY_MS = $oldDelay
    $env:FLUXPHRASE_AUTO_SHOW = $oldAutoShow
  }
}

$measure = Invoke-Scenario -Name 'measure' -Phrases $PhraseCount -IdleSec $IdleSeconds -PerfDelayMs 0 -Measure
$control = $null
if (-not $SkipControl) {
  $control = Invoke-Scenario -Name 'control' -Phrases 500 -IdleSec 0 -PerfDelayMs 250 -AutoShow
}

# ---- 包体积与运行时依赖 ----
$exeLen = (Get-Item $exe).Length
$exeMB = [Math]::Round($exeLen / $MB, 2)
Add-Judge -Name 'portable-exe-size' -Value $exeMB -Threshold $TH.ExeMB -Unit 'MB' -Note ("路径={0}" -f $exe)
$imports = @(Get-PeImports -Path $exe)
$vcImports = @($imports | Where-Object { $_ -match '(?i)^(vcruntime|msvcp|msvcr)' })
Add-Result -Name 'zero-third-party-runtime' -Verdict $(if ($vcImports.Count -eq 0) { 'PASS' } else { 'FAIL' }) `
          -Value $vcImports.Count -Limit '导入表无 VC 运行库' -Note ("imports=" + ($imports -join ','))

# ---------------------------------------------------------------- 报告落盘
$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
$reportPath = Join-Path $ReportDir ("resource-probe-{0}.txt" -f $stamp)
$lines = New-Object System.Collections.ArrayList
[void]$lines.Add("M5 资源与性能预算实测报告")
[void]$lines.Add(("时间: {0}" -f (Get-Date -Format 'yyyy-MM-dd HH:mm:ss')))
[void]$lines.Add(("被测程序: {0}" -f $exe))
[void]$lines.Add(("短语规模: {0} 条 / {1} 分类；空闲窗口: {2}s" -f $PhraseCount, $CategoryCount, $IdleSeconds))
[void]$lines.Add(("热键: {0}；INPUT 结构体: {1} 字节" -f $Hotkey, $inputSize))
[void]$lines.Add('')
[void]$lines.Add('== 判据结果 ==')
foreach ($r in $script:Results) {
  [void]$lines.Add(("[{0}] {1}  value={2}  limit={3}  {4}" -f $r.Verdict, $r.Name, $r.Value, $r.Limit, $r.Note))
}
[void]$lines.Add('')
[void]$lines.Add('== 原始采样 ==')
[void]$lines.Add(("tray idle samples MB (panel not created): " + (($measure['IdleSamplesMB']) -join ', ')))
[void]$lines.Add(("tray idle min MB: {0}" -f $measure['TrayIdleMinMB']))
[void]$lines.Add(("tray idle private commit max MB: {0}" -f $measure['TrayIdlePrivateMaxMB']))
[void]$lines.Add(("panel peak private commit MB: {0}" -f $measure['PanelPeakPrivateMB']))
[void]$lines.Add(("panel peak MB: {0} (samples={1})" -f $measure['PanelPeakMB'], $measure['PanelSampleCount']))
[void]$lines.Add(("hotkey app ms: {0}；external ms: {1}" -f $measure['HotkeyAppMs'], $measure['HotkeyExternalMs']))
[void]$lines.Add(("hotkey 投递方式: {0}；SendInput 错误码: {1}" -f $measure['HotkeyDeliveryMode'], $measure['HotkeySendInputError']))
if ($measure['HotkeyDeliveryMode'] -ne 'sendinput') {
  [void]$lines.Add('!! 口径提醒：本次热键投递不是真实键盘注入（SendInput 被系统拒收），而是直接向托盘宿主窗口投递 WM_HOTKEY。')
  [void]$lines.Add('!! 因此 hotkey-to-panel 判据**不含**「键盘事件 → 系统热键分发」这一段的耗时；该段需在解锁屏幕下另跑一次复测。')
}
[void]$lines.Add(("lib load ms: {0}" -f $measure['LibLoadMs']))
[void]$lines.Add(("list build ms (max): {0}；samples: {1}" -f $measure['ListBuildMaxMs'], $measure['ListBuildCount']))
[void]$lines.Add(("search filter ms: " + (($measure['SearchFilterMs']) -join ', ')))
[void]$lines.Add(("search hits: " + (($measure['SearchHits']) -join ', ')))
[void]$lines.Add(("full list rebuild ms (not gated): {0}" -f $measure['FullListRebuildMs']))
if ($control -ne $null) {
  [void]$lines.Add('')
  [void]$lines.Add('== 负控（注入人为延迟）==')
  [void]$lines.Add(("delay={0} ms；hotkey app ms={1}；search ms={2}" -f $control['PerfDelayMs'], $control['HotkeyAppMs'], (($control['SearchFilterMs']) -join ', ')))
}
$failed = @($script:Results | Where-Object { $_.Verdict -ne 'PASS' -and -not (Test-ExpectedFail $_.Name) })
$expectedFails = @($script:Results | Where-Object { $_.Verdict -ne 'PASS' -and (Test-ExpectedFail $_.Name) })
[void]$lines.Add('')
[void]$lines.Add(("failed checks: {0}" -f $failed.Count))
[void]$lines.Add(("expected-red checks (self-test bad samples + negative control): {0}" -f $expectedFails.Count))
[IO.File]::WriteAllLines($reportPath, $lines, [Text.UTF8Encoding]::new($false))
Write-Host ''
Write-Host ("== 报告已落盘：{0}" -f $reportPath)
Write-Host ("== failed checks: {0}" -f $failed.Count)
if ($failed.Count -gt 0) {
  foreach ($f in $failed) { Write-Host ("   FAIL: {0} (value={1} limit={2})" -f $f.Name, $f.Value, $f.Limit) }
  exit 1
}
exit 0
