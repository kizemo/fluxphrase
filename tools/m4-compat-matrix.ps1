# M4 compatibility matrix probe for FluxPhrase (ASCII only).
#
# Sends real text into real target apps with the built injector
# (build\Release\text-sender-tests.exe --inject ... --mode sendinput|clipboard)
# and READS THE TEXT BACK from the target, so a "sent" claim is backed by
# evidence from the target app itself.
#
# Read-back strategies (one per target kind):
#   title    : the target publishes the received text in its window title
#              (the browser fixture mirrors the textarea into document.title)
#   select   : click into the text control, Ctrl+A, Ctrl+C, read CF_UNICODETEXT
#   copy     : click into the control, Ctrl+C, read CF_UNICODETEXT
#   file     : the console app appends every line it receives to a file
#
# Every case runs a good sample (the marker must be found) and a bad sample
# (a marker that was never injected must NOT be found). A criterion that cannot
# tell those two apart is not accepted as evidence.
#
# Focus is verified before and after the injection. When the foreground lock
# refuses to hand the foreground over, the case is reported as SKIP, never FAIL.
#
# Usage:
#   pwsh -File tools\m4-compat-matrix.ps1
param(
  [string]$OutDir = 'F:\soft\00selfmade\fluxphrase\reports\m4',
  [int]$DelayMs = 3,
  [int]$SettleMs = 900,
  # Comma separated target names to run (empty = all). Used while a single
  # target is still being debugged; the final run always uses the full set.
  [string]$Only = ''
)
$ErrorActionPreference = 'Stop'

Add-Type @'
using System;
using System.Text;
using System.Runtime.InteropServices;
public static class MX {
  public delegate bool EnumProc(IntPtr h, IntPtr p);
  [StructLayout(LayoutKind.Sequential)] public struct KEYBDINPUT { public ushort wVk; public ushort wScan; public uint dwFlags; public uint time; public IntPtr dwExtraInfo; }
  // INPUTUNION must be 32 bytes on x64 (MOUSEINPUT is the largest member), so
  // INPUT is 40 bytes. With a short INPUT, SendInput fails with
  // ERROR_INVALID_PARAMETER and every keystroke is dropped silently.
  [StructLayout(LayoutKind.Explicit)] public struct INPUTUNION {
    [FieldOffset(0)] public KEYBDINPUT ki;
    [FieldOffset(24)] private long _pad;
  }
  [StructLayout(LayoutKind.Sequential)] public struct INPUT { public uint type; public INPUTUNION u; }
  [StructLayout(LayoutKind.Sequential)] public struct RECT { public int Left; public int Top; public int Right; public int Bottom; }
  [StructLayout(LayoutKind.Sequential)] public struct POINT { public int X; public int Y; }

  [DllImport("user32.dll")] public static extern bool EnumWindows(EnumProc cb, IntPtr p);
  [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetWindowTextW(IntPtr h, StringBuilder s, int n);
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetClassNameW(IntPtr h, StringBuilder s, int n);
  [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
  [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
  [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
  [DllImport("user32.dll")] public static extern bool BringWindowToTop(IntPtr h);
  [DllImport("user32.dll")] public static extern IntPtr SetActiveWindow(IntPtr h);
  [DllImport("user32.dll")] public static extern void SwitchToThisWindow(IntPtr h, bool fAltTab);
  [DllImport("user32.dll")] public static extern bool PostMessageW(IntPtr h, uint msg, IntPtr w, IntPtr l);
  [DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr h, int n);
  [DllImport("user32.dll")] public static extern bool AttachThreadInput(uint a, uint b, bool attach);
  [DllImport("user32.dll")] public static extern uint SendInput(uint n, INPUT[] p, int size);
  [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h, out RECT r);
  [DllImport("user32.dll")] public static extern bool ClientToScreen(IntPtr h, ref POINT p);
  [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
  [DllImport("user32.dll")] public static extern bool GetCursorPos(out POINT p);
  [DllImport("user32.dll")] public static extern void mouse_event(uint flags, uint dx, uint dy, uint data, IntPtr extra);
  [DllImport("user32.dll")] public static extern bool OpenClipboard(IntPtr h);
  [DllImport("user32.dll")] public static extern bool CloseClipboard();
  [DllImport("user32.dll")] public static extern bool EmptyClipboard();
  [DllImport("user32.dll")] public static extern IntPtr GetClipboardData(uint fmt);
  [DllImport("user32.dll")] public static extern IntPtr SetClipboardData(uint fmt, IntPtr h);
  [DllImport("kernel32.dll")] public static extern IntPtr GlobalAlloc(uint flags, UIntPtr size);
  [DllImport("kernel32.dll")] public static extern IntPtr GlobalLock(IntPtr h);
  [DllImport("kernel32.dll")] public static extern bool GlobalUnlock(IntPtr h);
  [DllImport("kernel32.dll")] public static extern uint GetCurrentThreadId();

  public static void SendCombo(ushort mod, ushort key) {
    INPUT[] ins = new INPUT[4];
    ins[0].type = 1; ins[0].u.ki.wVk = mod;
    ins[1].type = 1; ins[1].u.ki.wVk = key;
    ins[2].type = 1; ins[2].u.ki.wVk = key; ins[2].u.ki.dwFlags = 2;
    ins[3].type = 1; ins[3].u.ki.wVk = mod; ins[3].u.ki.dwFlags = 2;
    SendInput(4, ins, Marshal.SizeOf(typeof(INPUT)));
  }
  public static void SendKey(ushort key) {
    INPUT[] ins = new INPUT[2];
    ins[0].type = 1; ins[0].u.ki.wVk = key;
    ins[1].type = 1; ins[1].u.ki.wVk = key; ins[1].u.ki.dwFlags = 2;
    SendInput(2, ins, Marshal.SizeOf(typeof(INPUT)));
  }
  // Click in the middle of the client area, so the inner text control really
  // has the keyboard focus (a focused top level window is not enough).
  public static bool ClickClientCenter(IntPtr h) {
    RECT r;
    if (!GetClientRect(h, out r)) return false;
    POINT p;
    p.X = (r.Left + r.Right) / 2;
    p.Y = (r.Top + r.Bottom) / 2;
    if (!ClientToScreen(h, ref p)) return false;
    POINT old;
    GetCursorPos(out old);
    SetCursorPos(p.X, p.Y);
    mouse_event(0x0002, 0, 0, 0, IntPtr.Zero);   // LEFTDOWN
    mouse_event(0x0004, 0, 0, 0, IntPtr.Zero);   // LEFTUP
    SetCursorPos(old.X, old.Y);
    return true;
  }
  public static bool FocusHard(IntPtr h) {
    uint fgPid = 0;
    uint fgThread = GetWindowThreadProcessId(GetForegroundWindow(), out fgPid);
    uint me = GetCurrentThreadId();
    uint targetPid = 0;
    uint targetThread = GetWindowThreadProcessId(h, out targetPid);
    bool a1 = false, a2 = false;
    if (fgThread != me && fgThread != 0) { a1 = AttachThreadInput(me, fgThread, true); }
    if (targetThread != me && targetThread != fgThread) { a2 = AttachThreadInput(me, targetThread, true); }
    ShowWindow(h, 9);   // SW_RESTORE
    BringWindowToTop(h);
    SetForegroundWindow(h);
    SetActiveWindow(h);
    if (GetForegroundWindow() != h) { SwitchToThisWindow(h, true); }
    if (a2) { AttachThreadInput(me, targetThread, false); }
    if (a1) { AttachThreadInput(me, fgThread, false); }
    return GetForegroundWindow() == h;
  }
  public static bool FocusWithAlt(IntPtr h) {
    keybd_event(0x12, 0, 0, UIntPtr.Zero);
    keybd_event(0x12, 0, 2, UIntPtr.Zero);
    return FocusHard(h);
  }
  public static bool SetClipboardText(string s) {
    if (!OpenClipboard(IntPtr.Zero)) return false;
    EmptyClipboard();
    byte[] data = Encoding.Unicode.GetBytes(s);
    IntPtr mem = GlobalAlloc(0x0042, (UIntPtr)(data.Length + 2));
    IntPtr p = GlobalLock(mem);
    Marshal.Copy(data, 0, p, data.Length);
    Marshal.Copy(new byte[]{0,0}, 0, p + data.Length, 2);
    GlobalUnlock(mem);
    SetClipboardData(13, mem);
    CloseClipboard();
    return true;
  }
  // CF_HDROP (file drop list): a non-text clipboard flavour.
  public static bool SetClipboardFileDrop(string path) {
    if (!OpenClipboard(IntPtr.Zero)) return false;
    EmptyClipboard();
    byte[] name = Encoding.Unicode.GetBytes(path);
    IntPtr mem = GlobalAlloc(0x0042, (UIntPtr)(16 + name.Length + 4));
    IntPtr p = GlobalLock(mem);
    byte[] hdr = new byte[16];
    hdr[12] = 1; // fWide
    Marshal.Copy(hdr, 0, p, 16);
    Marshal.Copy(name, 0, p + 16, name.Length);
    Marshal.Copy(new byte[]{0,0,0,0}, 0, p + 16 + name.Length, 4);
    GlobalUnlock(mem);
    SetClipboardData(11, mem);
    CloseClipboard();
    return true;
  }
  public static string ClipKind() {
    if (!OpenClipboard(IntPtr.Zero)) return "busy";
    string kind = "empty";
    if (GetClipboardData(13) != IntPtr.Zero) kind = "text";
    else if (GetClipboardData(11) != IntPtr.Zero) kind = "files";
    else if (GetClipboardData(1) != IntPtr.Zero) kind = "bitmap";
    CloseClipboard();
    return kind;
  }
  [DllImport("user32.dll")] public static extern void keybd_event(byte vk, byte scan, uint flags, UIntPtr extra);
}
'@

$root = Split-Path -Parent (Split-Path -Parent $PSCommandPath)
$injector = Join-Path $root 'build\Release\text-sender-tests.exe'
$dumpScript = Join-Path $root 'tools\m4-console-dump.ps1'

$results = New-Object System.Collections.Generic.List[string]
$matrix = New-Object System.Collections.Generic.List[object]
$failures = 0
function Say([string]$line) {
  Write-Host $line
  $results.Add($line)
}
function Add-Matrix([string]$target, [string]$mode, [string]$status, [string]$note) {
  $matrix.Add([pscustomobject]@{ Target = $target; Mode = $mode; Status = $status; Note = $note })
}

if (-not (Test-Path $injector)) { Say ("BLOCKED: injector not found: {0}" -f $injector); exit 2 }
if (-not (Test-Path $dumpScript)) { Say ("BLOCKED: console dump helper not found: {0}" -f $dumpScript); exit 2 }

function Get-VisibleWindows() {
  $list = New-Object System.Collections.Generic.List[object]
  $cb = [MX+EnumProc]{
    param($h, $p)
    if ([MX]::IsWindowVisible($h)) {
      $sb = New-Object System.Text.StringBuilder 512
      [void][MX]::GetWindowTextW($h, $sb, 512)
      $cls = New-Object System.Text.StringBuilder 256
      [void][MX]::GetClassNameW($h, $cls, 256)
      $pid2 = [uint32]0
      [void][MX]::GetWindowThreadProcessId($h, [ref]$pid2)
      $list.Add([pscustomobject]@{ Hwnd = $h; Title = $sb.ToString(); Class = $cls.ToString(); Pid = $pid2 })
    }
    return $true
  }
  [void][MX]::EnumWindows($cb, [IntPtr]::Zero)
  return $list
}
function Wait-Window([string]$pattern, [int]$timeoutSec) {
  $deadline = (Get-Date).AddSeconds($timeoutSec)
  $rx = [regex]$pattern
  while ((Get-Date) -lt $deadline) {
    foreach ($w in Get-VisibleWindows) {
      if ($w.Title -ne '' -and $rx.IsMatch($w.Title)) { return $w }
    }
    Start-Sleep -Milliseconds 300
  }
  return $null
}
# Find a window by owning process. Word/Excel open with a first-run dialog or a
# localized title, so the process id is the only reliable handle there.
function Wait-WindowByPid([int]$targetPid, [int]$timeoutSec) {
  $deadline = (Get-Date).AddSeconds($timeoutSec)
  while ((Get-Date) -lt $deadline) {
    foreach ($w in Get-VisibleWindows) {
      if ($w.Pid -eq $targetPid -and $w.Title -ne '') { return $w }
    }
    Start-Sleep -Milliseconds 300
  }
  return $null
}
# Office opens with a first-run dialog (class NUIDialog) and a splash screen
# (class MsoSplash). Those windows sit on top and take the foreground, so the
# injection would land in the dialog instead of the document.
function Wait-WindowByClass([string]$classPattern, [int]$timeoutSec) {
  $deadline = (Get-Date).AddSeconds($timeoutSec)
  $rx = [regex]$classPattern
  while ((Get-Date) -lt $deadline) {
    foreach ($w in Get-VisibleWindows) {
      if ($w.Title -ne '' -and $rx.IsMatch($w.Class)) { return $w }
    }
    Start-Sleep -Milliseconds 300
  }
  return $null
}
function Dismiss-OfficePopups([int]$targetPid) {
  $closed = 0
  foreach ($w in Get-VisibleWindows) {
    if ($w.Pid -ne $targetPid) { continue }
    # NUIDialog: Office first run dialog. bosa_sdm_*: the Word Find and
    # Replace / Go To dialog and the Excel Go To dialog. #32770: a plain
    # Office message box. All of them are modal: while one is open the
    # document window ignores every keystroke, so the case would read back
    # nothing.
    if ($w.Class -eq 'NUIDialog' -or $w.Class -eq 'MsoSplash' -or $w.Class -eq 'MsoCommandBar' -or $w.Class -match '^bosa_sdm_' -or $w.Class -eq '#32770') {
      if ([MX]::PostMessageW($w.Hwnd, 0x0010, [IntPtr]::Zero, [IntPtr]::Zero)) { $closed++ }
    }
  }
  if ($closed -gt 0) { Start-Sleep -Milliseconds 400 }
  return $closed
}
# Office reuses an already running instance and keeps modal dialogs around.
# A leftover window from an earlier run therefore blocks this run (the modal
# swallows every keystroke and the new document opens in the old process).
# Clean up first - but only for processes whose visible windows are all ours,
# so a real user document is never touched.
function Cleanup-Office() {
  $m4Pattern = 'm4(word|sheet|note|host|vscode)'
  $dialogClasses = @('NUIDialog', 'MsoSplash', 'MsoCommandBar', 'bosa_sdm_msword', '#32770')
  $procs = @(Get-Process -Name WINWORD, EXCEL -ErrorAction SilentlyContinue)
  if ($procs.Count -eq 0) { return }
  foreach ($p in $procs) {
    $wins = @(Get-VisibleWindows | Where-Object { $_.Pid -eq $p.Id })
    $foreign = @($wins | Where-Object { ($_.Title -notmatch $m4Pattern) -and ($dialogClasses -notcontains $_.Class) -and ($_.Class -notmatch '^bosa_sdm_') })
    if ($foreign.Count -gt 0) {
      Say ("INFO  office cleanup: pid={0} skipped, it holds a window that is not ours ('{1}')" -f $p.Id, ($foreign | Select-Object -First 1).Title)
      continue
    }
    foreach ($w in $wins) {
      if (($w.Title -match $m4Pattern) -or ($dialogClasses -contains $w.Class) -or ($w.Class -match '^bosa_sdm_')) {
        [void][MX]::PostMessageW($w.Hwnd, 0x0010, [IntPtr]::Zero, [IntPtr]::Zero)
      }
    }
    Start-Sleep -Milliseconds 800
    $alive = Get-Process -Id $p.Id -ErrorAction SilentlyContinue
    if ($null -ne $alive) {
      try {
        $alive.Kill()
        Say ("INFO  office cleanup: killed leftover {0} pid={1}" -f $p.ProcessName, $p.Id)
      } catch {
        Say ("INFO  office cleanup: could not kill pid={0}: {1}" -f $p.Id, $_.Exception.Message)
      }
    }
  }
}
function Dump-Windows([string]$label) {
  $ws = Get-VisibleWindows
  Say ("INFO  visible windows ({0}): {1}" -f $label, $ws.Count)
  foreach ($w in $ws) {
    Say ("INFO    pid={0} hwnd=0x{1:X} class={2} title='{3}'" -f $w.Pid, $w.Hwnd.ToInt64(), $w.Class, $w.Title)
  }
}
# Move the foreground to the target window and VERIFY it. When the foreground
# lock refuses, the case must be reported as SKIP, never as FAIL.
function Focus-Window([IntPtr]$h) {
  for ($i = 0; $i -lt 5; $i++) {
    if ([MX]::FocusHard($h)) { break }
    Start-Sleep -Milliseconds 120
    if ([MX]::FocusWithAlt($h)) { break }
    Start-Sleep -Milliseconds 120
  }
  Start-Sleep -Milliseconds 250
  return ([MX]::GetForegroundWindow() -eq $h)
}
function Get-ForegroundHwnd() { return [MX]::GetForegroundWindow() }
function Get-WindowTitle([IntPtr]$h) {
  $sb = New-Object System.Text.StringBuilder 1024
  [void][MX]::GetWindowTextW($h, $sb, 1024)
  return $sb.ToString()
}
function Get-ClipText() {
  if (-not [MX]::OpenClipboard([IntPtr]::Zero)) { return '' }
  $h = [MX]::GetClipboardData(13)
  $text = ''
  if ($h -ne [IntPtr]::Zero) {
    $p = [System.Runtime.InteropServices.Marshal]::PtrToStringUni($h)
    if ($null -ne $p) { $text = $p }
  }
  [void][MX]::CloseClipboard()
  return $text
}
function Invoke-Inject([string]$text, [string]$mode) {
  $out = & $injector --inject $text --mode $mode --delay $DelayMs 2>&1 | Out-String
  return $out.Trim()
}
function Read-ConsoleText([int]$targetPid) {
  $outFile = Join-Path ([IO.Path]::GetTempPath()) ("m4-console-" + [Guid]::NewGuid().ToString('N').Substring(0, 8) + ".txt")
  $psi = New-Object System.Diagnostics.ProcessStartInfo
  $psi.FileName = (Get-Process -Id $PID).Path
  $psi.Arguments = "-NoProfile -File `"$dumpScript`" -TargetPid $targetPid -OutFile `"$outFile`""
  $psi.UseShellExecute = $false
  $psi.CreateNoWindow = $true
  $psi.RedirectStandardOutput = $true
  $psi.RedirectStandardError = $true
  $proc = [System.Diagnostics.Process]::Start($psi)
  [void]$proc.WaitForExit(20000)
  $text = ''
  $diag = ''
  if (Test-Path $outFile) { $text = [IO.File]::ReadAllText($outFile) }
  if (Test-Path ($outFile + '.diag')) { $diag = [IO.File]::ReadAllText($outFile + '.diag') }
  return [pscustomobject]@{ Text = $text; Diag = $diag }
}
# The criterion under test: "the target really received the text".
function Test-Received([string]$readback, [string]$expect) {
  if ($null -eq $readback) { return $false }
  return $readback.Contains($expect)
}
# The read back text itself is part of the evidence: without it a FAIL only
# says "not found", which is not enough to tell a product defect from a
# harness defect. Printable ASCII only, truncated.
function Get-ReadbackSample([string]$text, [int]$max = 120) {
  if ($null -eq $text) { return '' }
  $t = $text -replace "`r", '\r' -replace "`n", '\n'
  $t = [regex]::Replace($t, '[^\x20-\x7E]', '.')
  if ($t.Length -gt $max) { $t = $t.Substring(0, $max) + '...' }
  return $t
}

$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
# Unique tag: a window left over from an earlier run must never be mistaken
# for this run's target.
$script:runTag = (Get-Random -Minimum 100000 -Maximum 999999).ToString()
$tmp = Join-Path ([IO.Path]::GetTempPath()) ("fluxphrase-m4-matrix-" + $stamp + "-" + $script:runTag)
New-Item -ItemType Directory -Path $tmp -Force | Out-Null

# Host pages for the browser cases. The page mirrors the textarea content into
# document.title, so the read back does not depend on the clipboard or on the
# inner control having the focus.
function New-HostPage([string]$file, [string]$title) {
  $html = '<html><head><title>' + $title + '</title></head>' +
          '<body style="margin:0"><textarea id="t" autofocus ' +
          'style="font-size:20px;width:100%;height:100vh;border:0"></textarea>' +
          '<script>var t=document.getElementById("t");' +
          'function sync(){document.title="' + $title + '|"+t.value;}' +
          't.addEventListener("input",sync);sync();</script></body></html>'
  [IO.File]::WriteAllText($file, $html, (New-Object Text.UTF8Encoding($false)))
}
# Every fixture carries the run tag in its file name AND in its page title, so a
# window left over from an earlier run can never be mistaken for this run's
# target. (A stale "m4host.html" window once hijacked the chrome case.)
$hostHtml = Join-Path $tmp ('m4host' + $script:runTag + '.html')
New-HostPage $hostHtml ('m4host' + $script:runTag)
$edgeHtml = Join-Path $tmp ('m4hostedge' + $script:runTag + '.html')
New-HostPage $edgeHtml ('m4hostedge' + $script:runTag)
$hostFile = Join-Path $tmp ('m4note' + $script:runTag + '.txt')
[IO.File]::WriteAllText($hostFile, '', (New-Object Text.UTF8Encoding($false)))
$vscodeFile = Join-Path $tmp ('m4vscode' + $script:runTag + '.txt')
# Office only accepts input in a real document. With no document open, Word
# and Excel show the start screen (template gallery), which swallows every
# keystroke, so the read back finds nothing. Open a self made document
# instead: a minimal RTF for Word, a minimal XLSX for Excel.
function New-RtfFixture([string]$path) {
  [IO.File]::WriteAllText($path, '{\rtf1\ansi M4FIXTURE\par}', (New-Object Text.ASCIIEncoding))
}
function New-XlsxFixture([string]$path) {
  $parts = [ordered]@{
    '[Content_Types].xml' = '<?xml version="1.0" encoding="UTF-8" standalone="yes"?><Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types"><Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/><Default Extension="xml" ContentType="application/xml"/><Override PartName="/xl/workbook.xml" ContentType="application/vnd.openxmlformats-officedocument.spreadsheetml.sheet.main+xml"/><Override PartName="/xl/worksheets/sheet1.xml" ContentType="application/vnd.openxmlformats-officedocument.spreadsheetml.worksheet+xml"/></Types>'
    '_rels/.rels' = '<?xml version="1.0" encoding="UTF-8" standalone="yes"?><Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships"><Relationship Id="rId1" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument" Target="xl/workbook.xml"/></Relationships>'
    'xl/workbook.xml' = '<?xml version="1.0" encoding="UTF-8" standalone="yes"?><workbook xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main" xmlns:r="http://schemas.openxmlformats.org/officeDocument/2006/relationships"><sheets><sheet name="M4" sheetId="1" r:id="rId1"/></sheets></workbook>'
    'xl/_rels/workbook.xml.rels' = '<?xml version="1.0" encoding="UTF-8" standalone="yes"?><Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships"><Relationship Id="rId1" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/worksheet" Target="worksheets/sheet1.xml"/></Relationships>'
    'xl/worksheets/sheet1.xml' = '<?xml version="1.0" encoding="UTF-8" standalone="yes"?><worksheet xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main"><sheetData><row r="1"><c r="A1" t="inlineStr"><is><t>M4FIXTURE</t></is></c></row></sheetData></worksheet>'
  }
  $enc = New-Object Text.UTF8Encoding($false)
  $fs = [IO.File]::Open($path, [IO.FileMode]::Create)
  try {
    $zip = New-Object System.IO.Compression.ZipArchive($fs, [System.IO.Compression.ZipArchiveMode]::Create)
    try {
      foreach ($name in $parts.Keys) {
        $entry = $zip.CreateEntry($name)
        $stream = $entry.Open()
        $bytes = $enc.GetBytes($parts[$name])
        $stream.Write($bytes, 0, $bytes.Length)
        $stream.Dispose()
      }
    } finally { $zip.Dispose() }
  } finally { $fs.Dispose() }
}
$wordFile = Join-Path $tmp ('m4word' + $script:runTag + '.rtf')
New-RtfFixture $wordFile
$sheetFile = Join-Path $tmp ('m4sheet' + $script:runTag + '.xlsx')
New-XlsxFixture $sheetFile
[IO.File]::WriteAllText($vscodeFile, '', (New-Object Text.UTF8Encoding($false)))

# clipboard snapshot (best effort) so the run does not silently eat the user clipboard
$userClipBefore = Get-ClipText
$userClipKind = [MX]::ClipKind()
Say ("INFO  clipboard before the run: kind={0} textLen={1}" -f $userClipKind, $userClipBefore.Length)

# ---------------- target launchers ----------------
function Start-Notepad() {
  # The window may belong to an already running Notepad instance, so the title
  # is searched first and the process id is only the fallback.
  $p = Start-Process notepad.exe -ArgumentList @("`"$hostFile`"") -PassThru
  $w = Wait-Window ('m4note' + $script:runTag) 40
  if ($null -eq $w) { $w = Wait-WindowByPid $p.Id 20 }
  if ($null -eq $w) { Dump-Windows 'notepad'; return $null }
  return @{ Hwnd = $w.Hwnd; Pid = $w.Pid; Kind = 'clip'; Read = 'select'; Name = 'notepad' }
}
function Find-ChromeExe() {
  $cands = @(
    "$env:ProgramFiles\Google\Chrome\Application\chrome.exe",
    "${env:ProgramFiles(x86)}\Google\Chrome\Application\chrome.exe",
    "$env:LOCALAPPDATA\Google\Chrome\Application\chrome.exe"
  )
  foreach ($c in $cands) { if (Test-Path $c) { return $c } }
  $cmd = Get-Command chrome.exe -ErrorAction SilentlyContinue
  if ($null -ne $cmd) { return $cmd.Source }
  return $null
}
function Start-Chrome() {
  $exe = Find-ChromeExe
  if ($null -eq $exe) { return $null }
  $url = "file:///$($hostHtml -replace '\\','/')"
  [void](Start-Process $exe -ArgumentList @('--new-window', '--no-first-run', '--no-default-browser-check', $url) -PassThru)
  $w = Wait-Window ('m4host' + $script:runTag) 40
  if ($null -eq $w) { Dump-Windows 'chrome'; return $null }
  return @{ Hwnd = $w.Hwnd; Pid = $w.Pid; Kind = 'clip'; Read = 'title'; Name = 'chrome' }
}
function Find-Edge() {
  $cands = @(
    "$env:ProgramFiles\Microsoft\Edge\Application\msedge.exe",
    "${env:ProgramFiles(x86)}\Microsoft\Edge\Application\msedge.exe"
  )
  foreach ($c in $cands) { if (Test-Path $c) { return $c } }
  return $null
}
function Start-Edge() {
  $exe = Find-Edge
  if ($null -eq $exe) { return $null }
  $url = "file:///$($edgeHtml -replace '\\','/')"
  [void](Start-Process $exe -ArgumentList @('--new-window', '--no-first-run', '--no-default-browser-check', $url) -PassThru)
  $w = Wait-Window ('m4hostedge' + $script:runTag) 40
  if ($null -eq $w) { Dump-Windows 'edge'; return $null }
  return @{ Hwnd = $w.Hwnd; Pid = $w.Pid; Kind = 'clip'; Read = 'title'; Name = 'edge' }
}
function Start-Cmd() {
  # The console case reads the text back from a FILE that the console app
  # writes: on this machine cmd.exe is hosted by Windows Terminal (ConPTY),
  # which has no classic console screen buffer to read. The batch file sets
  # its own title, so no quoting is needed on the command line.
  $tag = 'M4CMD' + $script:runTag
  $outFile = Join-Path $tmp ('cmd-out.txt')
  $bat = Join-Path $tmp 'cmd-case.bat'
  $batBody = "@echo off`r`ntitle $tag`r`n:loop`r`nset /p line=`r`n>>`"$outFile`" echo %line%`r`ngoto loop`r`n"
  [IO.File]::WriteAllText($bat, $batBody, (New-Object Text.ASCIIEncoding))
  $p = Start-Process cmd.exe -ArgumentList @('/k', $bat) -PassThru
  $w = Wait-Window $tag 40
  if ($null -eq $w) { $w = Wait-WindowByPid $p.Id 15 }
  if ($null -eq $w) { Dump-Windows 'cmd'; return $null }
  return @{ Hwnd = $w.Hwnd; Pid = $p.Id; Kind = 'console'; Read = 'file'; OutFile = $outFile; Name = 'cmd' }
}
function Start-PowerShell() {
  $tag = 'M4PWSH' + $script:runTag
  $outFile = Join-Path $tmp 'pwsh-out.txt'
  $ps1 = Join-Path $tmp 'pwsh-case.ps1'
  $body = "[Console]::Title='$tag'`r`n" +
          "`$out = '$outFile'`r`n" +
          'while ($true) {' + "`r`n" +
          '  $l = Read-Host' + "`r`n" +
          '  Add-Content -LiteralPath $out -Value $l' + "`r`n" +
          '}' + "`r`n"
  [IO.File]::WriteAllText($ps1, $body, (New-Object Text.ASCIIEncoding))
  $p = Start-Process powershell.exe -ArgumentList @('-NoProfile', '-NoExit', '-File', $ps1) -PassThru
  $w = Wait-Window $tag 40
  if ($null -eq $w) { $w = Wait-WindowByPid $p.Id 15 }
  if ($null -eq $w) { Dump-Windows 'powershell'; return $null }
  return @{ Hwnd = $w.Hwnd; Pid = $p.Id; Kind = 'console'; Read = 'file'; OutFile = $outFile; Name = 'powershell' }
}
function Start-Word() {
  $exe = @("$env:ProgramFiles\Microsoft Office\root\Office16\WINWORD.EXE", "${env:ProgramFiles(x86)}\Microsoft Office\root\Office16\WINWORD.EXE") | Where-Object { Test-Path $_ } | Select-Object -First 1
  if ($null -eq $exe) { return $null }
  $p = Start-Process $exe -ArgumentList @("`"$wordFile`"") -PassThru
  # The document window is class OpusApp; the title carries the fixture name.
  $w = Wait-Window ('m4word' + $script:runTag) 60
  if ($null -eq $w) { $w = Wait-WindowByClass 'OpusApp' 20 }
  if ($null -eq $w) { $w = Wait-WindowByPid $p.Id 20 }
  if ($null -eq $w) { Dump-Windows 'word'; return $null }
  [void](Dismiss-OfficePopups $w.Pid)
  return @{ Hwnd = $w.Hwnd; Pid = $w.Pid; Kind = 'office'; Office = 'word'; Read = 'select'; Name = 'word' }
}
function Start-Excel() {
  $exe = @("$env:ProgramFiles\Microsoft Office\root\Office16\EXCEL.EXE", "${env:ProgramFiles(x86)}\Microsoft Office\root\Office16\EXCEL.EXE") | Where-Object { Test-Path $_ } | Select-Object -First 1
  if ($null -eq $exe) { return $null }
  $p = Start-Process $exe -ArgumentList @("`"$sheetFile`"") -PassThru
  # The workbook window class is XLMAIN (EXCEL7 does not exist on this build).
  $w = Wait-Window ('m4sheet' + $script:runTag) 60
  if ($null -eq $w) { $w = Wait-WindowByClass 'XLMAIN' 20 }
  if ($null -eq $w) { $w = Wait-WindowByPid $p.Id 20 }
  if ($null -eq $w) { Dump-Windows 'excel'; return $null }
  [void](Dismiss-OfficePopups $w.Pid)
  return @{ Hwnd = $w.Hwnd; Pid = $w.Pid; Kind = 'office'; Office = 'excel'; Read = 'copy'; Name = 'excel' }
}
function Start-VsCode() {
  $exe = @("$env:LOCALAPPDATA\Programs\Microsoft VS Code\Code.exe", "$env:ProgramFiles\Microsoft VS Code\Code.exe") | Where-Object { Test-Path $_ } | Select-Object -First 1
  if ($null -eq $exe) {
    $cmd = Get-Command code.cmd -ErrorAction SilentlyContinue
    if ($null -eq $cmd) { return $null }
    $exe = $cmd.Source
  }
  # NOTE: the file name must differ from the notepad fixture, otherwise the
  # window search finds the notepad window instead of the VS Code window.
  [void](Start-Process $exe -ArgumentList @('--new-window', $vscodeFile) -PassThru)
  $w = Wait-Window ('m4vscode' + $script:runTag) 45
  if ($null -eq $w) { Dump-Windows 'vscode'; return $null }
  return @{ Hwnd = $w.Hwnd; Pid = $w.Pid; Kind = 'clip'; Read = 'select'; Name = 'vscode' }
}

# ---------------- the case runner ----------------
function Get-WindowInfo([IntPtr]$h) {
  $sb = New-Object System.Text.StringBuilder 512
  [void][MX]::GetClassNameW($h, $sb, 512)
  $cls = $sb.ToString()
  $sb2 = New-Object System.Text.StringBuilder 512
  [void][MX]::GetWindowTextW($h, $sb2, 512)
  return ("{0} | '{1}'" -f $cls, $sb2.ToString())
}
function Invoke-MatrixCase($target) {
  foreach ($mode in @('sendinput', 'clipboard')) {
    $recorded = $false
    $skipNote = ''
    # Two attempts: a modal dialog that pops up while the case runs steals the
    # foreground and makes the case meaningless. Dismiss it and try again.
    for ($attempt = 1; $attempt -le 2 -and -not $recorded; $attempt++) {
    $marker = 'M4MARK' + (Get-Random -Minimum 1000 -Maximum 9999)
    $never = 'M4NEVER' + (Get-Random -Minimum 1000 -Maximum 9999)
    # The product sends to the foreground window, so the target has to BE the
    # foreground window. When the foreground lock refuses, the case is SKIP.
    if ($target.Kind -eq 'office') {
      # A first-run dialog may pop up again between the cases.
      [void](Dismiss-OfficePopups $target.Pid)
    }
    if (-not (Focus-Window $target.Hwnd)) {
      $fg = Get-ForegroundHwnd
      Say ("SKIP  {0} / {1}  could not move the foreground to the target (fg=0x{2:X} {3})" -f $target.Name, $mode, $fg.ToInt64(), (Get-WindowInfo $fg))
      $skipNote = 'foreground could not be moved to the target window'
      continue
    }
    # A focused top level window is not enough: the inner text control has to
    # own the keyboard focus, otherwise the characters land nowhere.
    [void][MX]::ClickClientCenter($target.Hwnd)
    Start-Sleep -Milliseconds 250
    # Office: put the caret where the text has to land, so the read back is
    # deterministic. Word -> caret at the start of the document. Excel -> cell
    # A1 in the grid. (The Excel Name Box is a trap: it swallows the text and
    # Ctrl+C then copies the cell reference instead of the content.)
    if ($target.Office -eq 'word') {
      # Ctrl+Home is VK_HOME (0x24). Using the letter key instead opens the
      # Replace dialog, which is modal and steals the foreground.
      [MX]::SendCombo(0x11, 0x24)   # Ctrl+Home
      Start-Sleep -Milliseconds 250
    } elseif ($target.Office -eq 'excel') {
      # Leave the Name Box (Escape) and jump to A1 with Ctrl+Home. The Go To
      # dialog is deliberately not used: it is a modal window that steals the
      # foreground and can stay open.
      [MX]::SendKey(0x1B)           # Escape
      Start-Sleep -Milliseconds 150
      [MX]::SendCombo(0x11, 0x24)   # Ctrl+Home -> cell A1, grid focused
      Start-Sleep -Milliseconds 300
    }
    # The clipboard channel must not be skipped just because the user's
    # clipboard holds formats we cannot restore (then the product degrades to
    # typing). Put a plain text value there first, so the case really
    # exercises paste, and the raw line shows channel=clipboard degraded=0.
    if ($mode -eq 'clipboard') {
      [void][MX]::SetClipboardText('M4PRE' + (Get-Random -Minimum 1000 -Maximum 9999))
      Start-Sleep -Milliseconds 200
    }
    $raw = Invoke-Inject $marker $mode
    $ok = $raw -match 'ok=1'
    $fgAfter = Get-ForegroundHwnd
    if ($fgAfter -ne $target.Hwnd) {
      Say ("SKIP  {0} / {1}  foreground was lost during the injection (fg=0x{2:X} {3})" -f $target.Name, $mode, $fgAfter.ToInt64(), (Get-WindowInfo $fgAfter))
      if ($target.Kind -eq 'office') { [void](Dismiss-OfficePopups $target.Pid) }
      $skipNote = 'foreground was lost during the injection'
      continue
    }
    Start-Sleep -Milliseconds $SettleMs
    # Excel keeps the cell in edit mode until the entry is committed.
    if ($target.Office -eq 'excel') {
      [MX]::SendKey(0x0D)
      Start-Sleep -Milliseconds 400
    }
    $readback = ''
    $diagNote = ''
    if ($target.Read -eq 'title') {
      # The page mirrors the textarea into the window title.
      $readback = Get-WindowTitle $target.Hwnd
    } elseif ($target.Office -eq 'word') {
      [void][MX]::ClickClientCenter($target.Hwnd)
      Start-Sleep -Milliseconds 250
      [MX]::SendCombo(0x11, 0x24)   # Ctrl+Home (VK_HOME, not the letter H)
      Start-Sleep -Milliseconds 200
      [MX]::SendCombo(0x11, 0x41)   # Ctrl+A
      Start-Sleep -Milliseconds 350
      # Sentinel before the copy: if the clipboard still holds it afterwards the
      # copy never happened (harness problem), which is not the same as "the
      # app did not receive the text".
      $sentinel = 'M4SENT' + (Get-Random -Minimum 1000 -Maximum 9999)
      [void][MX]::SetClipboardText($sentinel)
      Start-Sleep -Milliseconds 150
      [MX]::SendCombo(0x11, 0x43)   # Ctrl+C
      Start-Sleep -Milliseconds 800
      $readback = Get-ClipText
      if ($readback -eq $sentinel) { $diagNote = ' diag=copy-failed-sentinel-unchanged' }
    } elseif ($target.Office -eq 'excel') {
      [MX]::SendCombo(0x11, 0x24)   # Ctrl+Home -> cell A1
      Start-Sleep -Milliseconds 400
      $sentinel = 'M4SENT' + (Get-Random -Minimum 1000 -Maximum 9999)
      [void][MX]::SetClipboardText($sentinel)
      Start-Sleep -Milliseconds 150
      [MX]::SendCombo(0x11, 0x43)   # Ctrl+C
      Start-Sleep -Milliseconds 800
      $readback = Get-ClipText
      if ($readback -eq $sentinel) { $diagNote = ' diag=copy-failed-sentinel-unchanged' }
    } elseif ($target.Read -eq 'select') {
      [void][MX]::ClickClientCenter($target.Hwnd)
      Start-Sleep -Milliseconds 200
      [MX]::SendCombo(0x11, 0x41)   # Ctrl+A
      Start-Sleep -Milliseconds 300
      # Put a sentinel in the clipboard BEFORE the copy. If the clipboard still
      # holds the sentinel afterwards, the copy never happened (harness problem)
      # and that is different from "the app really did not receive the text".
      $sentinel = 'M4SENT' + (Get-Random -Minimum 1000 -Maximum 9999)
      [void][MX]::SetClipboardText($sentinel)
      Start-Sleep -Milliseconds 150
      [MX]::SendCombo(0x11, 0x43)   # Ctrl+C
      Start-Sleep -Milliseconds 600
      $readback = Get-ClipText
      if ($readback -eq $sentinel) { $diagNote = ' diag=copy-failed-sentinel-unchanged' }
    } elseif ($target.Read -eq 'copy') {
      [void][MX]::ClickClientCenter($target.Hwnd)
      Start-Sleep -Milliseconds 200
      $sentinel = 'M4SENT' + (Get-Random -Minimum 1000 -Maximum 9999)
      [void][MX]::SetClipboardText($sentinel)
      Start-Sleep -Milliseconds 150
      [MX]::SendCombo(0x11, 0x43)   # Ctrl+C
      Start-Sleep -Milliseconds 600
      $readback = Get-ClipText
      if ($readback -eq $sentinel) { $diagNote = ' diag=copy-failed-sentinel-unchanged' }
    } else {
      # Console target: the app appends every line it receives to a file.
      [void][MX]::SendKey(0x0D)      # Enter, so the app consumes the typed line
      Start-Sleep -Milliseconds 1200
      if ($target.OutFile -and (Test-Path $target.OutFile)) {
        $readback = [IO.File]::ReadAllText($target.OutFile)
      }
      if ($readback.Length -eq 0) {
        # Fall back to the classic console screen buffer (conhost, not ConPTY).
        $dump = Read-ConsoleText $target.Pid
        $readback = $dump.Text
        if ($readback.Length -eq 0) { $diagNote = " diag={" + ($dump.Diag -replace "`r?`n", ";") + "}" }
      }
    }
    $good = Test-Received $readback $marker
    $bad = Test-Received $readback $never
    $status = if ($ok -and $good -and (-not $bad)) { 'PASS' } else { 'FAIL' }
    $note = ("inject={0} good={1} bad={2} len={3}{4} read='{5}' raw={6}" -f ($ok ? 'ok=1' : 'inject-failed'), $good, $bad, $readback.Length, $diagNote, (Get-ReadbackSample $readback), (($raw -replace "`r?`n", " ").Trim()))
    Say ("{0}  {1} / {2}  {3}" -f $status.PadRight(4), $target.Name, $mode, $note)
    Add-Matrix $target.Name $mode $status $note
    if ($status -eq 'FAIL') { $script:failures++ }
    $recorded = $true
    }
    if (-not $recorded) {
      Say ("SKIP  {0} / {1}  {2}" -f $target.Name, $mode, $skipNote)
      Add-Matrix $target.Name $mode 'SKIP' $skipNote
    }
  }
}

# ---------------- run the matrix ----------------
Say ("INFO  injector = {0}" -f $injector)
# Start from a clean Office state (leftover modal dialogs block everything).
Cleanup-Office
# Prove the input plumbing is sound: on x64 SendInput only accepts a 40 byte
# INPUT. A wrong size makes every keystroke vanish without an error.
$inputStructSize = [System.Runtime.InteropServices.Marshal]::SizeOf([type]'MX+INPUT')
Say ("INFO  SendInput struct size = {0} (must be 40 on x64)" -f $inputStructSize)
$launchers = @(
  @{ name = 'notepad'; fn = { Start-Notepad } },
  @{ name = 'chrome'; fn = { Start-Chrome } },
  @{ name = 'edge'; fn = { Start-Edge } },
  @{ name = 'cmd'; fn = { Start-Cmd } },
  @{ name = 'powershell'; fn = { Start-PowerShell } },
  @{ name = 'vscode'; fn = { Start-VsCode } },
  @{ name = 'word'; fn = { Start-Word } },
  @{ name = 'excel'; fn = { Start-Excel } }
)
$started = New-Object System.Collections.Generic.List[object]
foreach ($l in $launchers) {
  if ($Only -and ($Only.Split(',') -notcontains $l.name)) { continue }
  $t = & $l.fn
  if ($null -eq $t) {
    Say ("SKIP  {0}  not available or no window appeared" -f $l.name)
    Add-Matrix $l.name 'all' 'SKIP' 'not installed or no window appeared'
    continue
  }
  Say ("INFO  {0} window hwnd=0x{1:X} pid={2} readback={3}" -f $t.Name, $t.Hwnd.ToInt64(), $t.Pid, $t.Read)
  $started.Add($t)
  Invoke-MatrixCase $t
}

# ---------------- extra criterion: Unicode (CJK) text reaches the target ----------------
$notepad = $started | Where-Object { $_.Name -eq 'notepad' } | Select-Object -First 1
if ($null -ne $notepad) {
  # The CJK marker is built from code points so this script stays pure ASCII.
  $cjk = 'M4' + [char]0x4E0A + [char]0x5C4F + (Get-Random -Minimum 1000 -Maximum 9999)
  if (Focus-Window $notepad.Hwnd) {
    [void][MX]::ClickClientCenter($notepad.Hwnd)
    Start-Sleep -Milliseconds 250
    $raw = Invoke-Inject $cjk 'sendinput'
    Start-Sleep -Milliseconds $SettleMs
    [void][MX]::ClickClientCenter($notepad.Hwnd)
    Start-Sleep -Milliseconds 200
    [MX]::SendCombo(0x11, 0x41)
    Start-Sleep -Milliseconds 300
    $sentinel = 'M4SENT' + (Get-Random -Minimum 1000 -Maximum 9999)
    [void][MX]::SetClipboardText($sentinel)
    Start-Sleep -Milliseconds 150
    [MX]::SendCombo(0x11, 0x43)
    Start-Sleep -Milliseconds 600
    $readback = Get-ClipText
    $good = Test-Received $readback $cjk
    $status = if ($good) { 'PASS' } else { 'FAIL' }
    Say ("{0}  notepad / sendinput / cjk  found={1} raw={2}" -f $status.PadRight(4), $good, (($raw -replace "`r?`n", " ").Trim()))
    Add-Matrix 'notepad' 'sendinput-cjk' $status ("cjk marker found={0}" -f $good)
    if ($status -eq 'FAIL') { $script:failures++ }
  } else {
    Say "SKIP  notepad / sendinput / cjk  foreground could not be moved to the target"
    Add-Matrix 'notepad' 'sendinput-cjk' 'SKIP' 'foreground could not be moved to the target window'
  }
} else {
  Say "SKIP  cjk case (notepad not available)"
}

# ---------------- extra criterion: the clipboard is restored after a clipboard send ----------------
$notepad2 = $started | Where-Object { $_.Name -eq 'notepad' } | Select-Object -First 1
if ($null -ne $notepad2) {
  $original = 'M4ORIGINAL' + (Get-Random -Minimum 1000 -Maximum 9999)
  [void][MX]::SetClipboardText($original)
  if (-not (Focus-Window $notepad2.Hwnd)) {
    Say "SKIP  clipboard restore  foreground could not be moved to the target"
    Add-Matrix 'clipboard' 'restore' 'SKIP' 'foreground could not be moved to the target window'
  } else {
    Start-Sleep -Milliseconds 300
    $raw = Invoke-Inject 'M4CLIPTARGET' 'clipboard'
    Start-Sleep -Milliseconds 400
    $after = Get-ClipText
    $restored = ($after -eq $original)
    Say ("{0}  clipboard restore after clipboard send  restored={1} (now='{2}') raw={3}" -f $(if ($restored) { 'PASS' } else { 'FAIL' }).PadRight(4), $restored, $after, (($raw -replace "`r?`n", " ").Trim()))
    Add-Matrix 'clipboard' 'restore' $(if ($restored) { 'PASS' } else { 'FAIL' }) ("clipboard after send = '{0}'" -f $after)
    if (-not $restored) { $script:failures++ }
  }

  # non-text clipboard must degrade and must not be replaced by the injected text
  $dropFile = Join-Path $tmp 'drop-target.txt'
  [IO.File]::WriteAllText($dropFile, 'x', (New-Object Text.UTF8Encoding($false)))
  [void][MX]::SetClipboardFileDrop($dropFile)
  $kindBefore = [MX]::ClipKind()
  if (-not (Focus-Window $notepad2.Hwnd)) {
    Say "SKIP  non-text clipboard  foreground could not be moved to the target"
    Add-Matrix 'clipboard' 'non-text-degrade' 'SKIP' 'foreground could not be moved to the target window'
  } else {
    Start-Sleep -Milliseconds 300
    $raw2 = Invoke-Inject 'M4DEGRADE' 'clipboard'
    Start-Sleep -Milliseconds 400
    $kindAfter = [MX]::ClipKind()
    $degraded = ($raw2 -match 'degraded=1')
    $kept = ($kindAfter -eq 'files')
    $ok = ($degraded -and $kept)
    Say ("{0}  non-text clipboard degrades and is untouched  kindBefore={1} kindAfter={2} degraded={3} raw={4}" -f $(if ($ok) { 'PASS' } else { 'FAIL' }).PadRight(4), $kindBefore, $kindAfter, $degraded, (($raw2 -replace "`r?`n", " ").Trim()))
    Add-Matrix 'clipboard' 'non-text-degrade' $(if ($ok) { 'PASS' } else { 'FAIL' }) ("kindBefore={0} kindAfter={1} degraded={2}" -f $kindBefore, $kindAfter, $degraded)
    if (-not $ok) { $script:failures++ }
  }
} else {
  Say "SKIP  clipboard criteria (notepad not available)"
}

# ---------------- restore the user clipboard (best effort) ----------------
if ($userClipKind -eq 'text' -and $userClipBefore.Length -gt 0) {
  [void][MX]::SetClipboardText($userClipBefore)
  Say "INFO  user clipboard restored (text)"
} else {
  Say ("INFO  user clipboard was '{0}' at start and could not be restored byte for byte" -f $userClipKind)
}

# ---------------- items that need a human ----------------
$manual = @(
  @{ item = 'wechat'; note = 'needs a logged-in account; inject into a real chat input box by hand' },
  @{ item = 'qq'; note = 'needs a logged-in account' },
  @{ item = 'tim'; note = 'needs a logged-in account' },
  @{ item = 'windows-terminal'; note = 'Windows Terminal runs on ConPTY, which has no classic console screen buffer; the console path is covered by the cmd case, which reads the line back from a file' },
  @{ item = 'elevated-window'; note = 'needs a target window above our integrity level; the decision logic is covered by test_elevated_target_higher_level_is_elevated and test_plan_elevated_target_manual_paste' },
  @{ item = 'remote-desktop'; note = 'needs an active RDP session; the decision logic is covered by test_plan_remote_session_flagged_but_allowed' },
  @{ item = 'game'; note = 'raw input games ignore SendInput; needs a human run' }
)
foreach ($m in $manual) { Add-Matrix $m.item 'n/a' 'MANUAL' $m.note }

# ---------------- report ----------------
if (-not (Test-Path $OutDir)) { New-Item -ItemType Directory -Path $OutDir -Force | Out-Null }
$report = Join-Path $OutDir ("compat-matrix-" + $stamp + ".txt")
$lines = New-Object System.Collections.Generic.List[string]
$lines.Add("FluxPhrase M4 compatibility matrix")
$lines.Add("generated: " + (Get-Date -Format 'yyyy-MM-dd HH:mm:ss'))
$lines.Add("")
$lines.Add(("| {0} | {1} | {2} | {3} |" -f 'target', 'mode', 'status', 'note'))
$lines.Add('| --- | --- | --- | --- |')
foreach ($r in $matrix) {
  $lines.Add(("| {0} | {1} | {2} | {3} |" -f $r.Target, $r.Mode, $r.Status, $r.Note))
}
$lines.Add("")
$lines.Add("failed cases: " + $failures)
[IO.File]::WriteAllLines($report, $lines, (New-Object Text.UTF8Encoding($false)))
Say ("report: {0}" -f $report)
Say ("failed cases: {0}" -f $failures)
if ($failures -gt 0) { exit 1 }
exit 0
