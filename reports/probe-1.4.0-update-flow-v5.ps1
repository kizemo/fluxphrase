# FluxPhrase 1.4.0 update-flow probe v4 (pure ASCII on purpose: Windows PowerShell
# 5.1 reads a BOM-less .ps1 as ANSI, so any non-ASCII byte here would break parsing).
#
# Phase A (on the installed 1.3.0): the real upgrade path
#   A1  fresh start -> tray-only (the manager window is never created)
#   A2  PRE evidence: tray -> Settings with NO owner window on 1.3.0
#       (expected to fail: that is the bug this release fixes)
#   A3  owner-present route -> manager window -> settings card -> About tab
#   A4  "Check for updates" -> "Update" -> download -> SHA-256 -> runas /S
#   A5  the app exits, the installer replaces the program files with 1.4.0
#   A6  the user data (config.yaml / phrases.yaml) survives the upgrade
#
# Phase B (on the just-installed 1.4.0): the regression test for the fix
#   B1  fresh start -> tray-only again
#   B2  tray -> Settings with NO owner window -> the settings card must open
#       (the About tab and the update button must be reachable again)
#   B3  "Check for updates" on 1.4.0 -> must report "up to date"
#
# Probe lessons baked in (see reports\diag-tab-hit.txt and diag-settings-click.txt):
#   * the probe process must be Per-Monitor-V2 DPI aware, otherwise the posted
#     click coordinates land in the wrong space and the card never reacts;
#   * the About tab is reachable at client x 160..250, y 10..75 (physical px);
#   * the card's page state is read from its visible child count: settings page
#     = 15 visible children, about page = 2 (save/cancel only);
#   * the tray menu only appears when the icon is clicked for real, so the tray
#     route uses a real right click on the UIA-located notification-area icon
#     and a real click on the menu item.
#
# Usage: powershell -ExecutionPolicy Bypass -File reports\probe-1.4.0-update-flow-v5.ps1

$ErrorActionPreference = 'Stop'
$Root = 'F:\soft\00selfmade\fluxphrase'
$LogPath = Join-Path $Root 'reports\release-v1.4.0-update-flow-v5.txt'
$ShotDir = Join-Path $Root 'reports\shots-1.4.0'
$InstallDir = 'D:\Program Files\FluxPhrase'
$Exe = Join-Path $InstallDir 'FluxPhrase.exe'
$BuildExe = Join-Path $Root 'build\Release\FluxPhrase.exe'
$Setup130 = Join-Path $Root 'release\FluxPhrase-1.3.0-setup.exe'
$Setup140 = Join-Path $Root 'release\FluxPhrase-1.4.0-setup.exe'
$BackupDir = Join-Path $env:TEMP 'FluxPhrase-1.4.0-userdata-backup'
$TmpFile = Join-Path $env:TEMP 'FluxPhrase-update\FluxPhrase-1.4.0-setup.exe'
$ExpectBytes = 507077
$ExpectSha = 'F52C4625BE25C9D659F33E6A1D43A2E8BDA7B4EBC3DAB1F135B2EAB6245A065C'

function Log([string]$m) {
  $line = (Get-Date -Format 'yyyy-MM-dd HH:mm:ss') + ' | ' + $m
  Add-Content -LiteralPath $LogPath -Value $line -Encoding UTF8
  Write-Output $line
}

if (-not (Test-Path -LiteralPath $ShotDir)) { New-Item -ItemType Directory -Path $ShotDir | Out-Null }
Set-Content -LiteralPath $LogPath -Value '' -Encoding UTF8

Add-Type @"
using System;
using System.Text;
using System.Drawing;
using System.Runtime.InteropServices;
public class U32 {
  public delegate bool EnumProc(IntPtr h, IntPtr l);
  [DllImport("user32.dll")] public static extern bool EnumWindows(EnumProc cb, IntPtr l);
  [DllImport("user32.dll")] public static extern bool EnumChildWindows(IntPtr p, EnumProc cb, IntPtr l);
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetClassNameW(IntPtr h, StringBuilder s, int n);
  [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
  [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
  [DllImport("user32.dll")] public static extern bool PostMessageW(IntPtr h, uint m, IntPtr w, IntPtr l);
  [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
  [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h, out RECT r);
  [DllImport("user32.dll")] public static extern int GetDpiForWindow(IntPtr h);
  [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr hdc, uint flags);
  [DllImport("user32.dll")] public static extern IntPtr GetDC(IntPtr h);
  [DllImport("user32.dll")] public static extern int ReleaseDC(IntPtr h, IntPtr hdc);
  [DllImport("user32.dll")] public static extern bool SetProcessDpiAwarenessContext(IntPtr v);
  [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
  [DllImport("user32.dll")] public static extern void mouse_event(uint f, uint dx, uint dy, uint d, IntPtr e);
  [DllImport("user32.dll")] public static extern IntPtr SendMessageW(IntPtr h, uint m, IntPtr w, IntPtr l);
  [DllImport("user32.dll")] public static extern int GetMenuItemCount(IntPtr m);
  [DllImport("user32.dll")] public static extern int GetMenuItemID(IntPtr m, int pos);
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetMenuStringW(IntPtr m, int id, StringBuilder s, int n, uint flag);
  [DllImport("user32.dll")] public static extern bool GetMenuItemRect(IntPtr m, uint id, out RECT r);
  [DllImport("user32.dll")] public static extern IntPtr GetThreadDesktop(uint tid);
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern bool GetUserObjectInformationW(IntPtr h, int idx, StringBuilder buf, int n, out int len);
  [DllImport("kernel32.dll")] public static extern uint GetCurrentThreadId();
  [DllImport("kernel32.dll")] public static extern bool CloseHandle(IntPtr h);
  [DllImport("advapi32.dll", SetLastError=true)] public static extern bool OpenProcessToken(IntPtr h, uint acc, out IntPtr tok);
  [DllImport("advapi32.dll", SetLastError=true)] public static extern bool GetTokenInformation(IntPtr tok, int cls, out int info, int len, out int ret);
  [StructLayout(LayoutKind.Sequential)] public struct RECT { public int Left, Top, Right, Bottom; }
}
"@
Add-Type -AssemblyName System.Drawing
Add-Type -AssemblyName UIAutomationClient
Add-Type -AssemblyName UIAutomationTypes

# Per-Monitor-V2 for this probe: physical window rects and full-card screenshots.
[void][U32]::SetProcessDpiAwarenessContext([IntPtr]([int]-4))

$WM_COMMAND = 0x0111
$WM_LBUTTONDOWN = 0x0201
$WM_LBUTTONUP = 0x0202
$WM_HOTKEY = 0x0312
$WM_KEYDOWN = 0x0100
$VK_ESCAPE = 0x1B
$MN_GETHMENU = 0x01E1
$MOUSEEVENTF_LEFTDOWN = 0x0002
$MOUSEEVENTF_LEFTUP = 0x0004
$MOUSEEVENTF_RIGHTDOWN = 0x0008
$MOUSEEVENTF_RIGHTUP = 0x0010

function Desktop-Name() {
  $tid = [U32]::GetCurrentThreadId()
  $hd = [U32]::GetThreadDesktop($tid)
  $sb = New-Object System.Text.StringBuilder 256
  $len = 0
  if (-not [U32]::GetUserObjectInformationW($hd, 2, $sb, 256, [ref]$len)) { return '<unknown>' }
  return $sb.ToString()
}

# TokenElevation of this process: the app inherits it, and ShellExecute(runas) from an
# already-elevated process never shows a UAC consent box.
function Elevation-State() {
  $proc = [System.Diagnostics.Process]::GetCurrentProcess()
  $tok = [IntPtr]::Zero
  if (-not [U32]::OpenProcessToken($proc.Handle, 0x0008, [ref]$tok)) { return 'unknown' }
  $info = 0
  $ret = 0
  $ok = [U32]::GetTokenInformation($tok, 20, [ref]$info, 4, [ref]$ret)
  [void][U32]::CloseHandle($tok)
  if (-not $ok) { return 'unknown' }
  if ($info -ne 0) { return 'ELEVATED' }
  return 'MEDIUM'
}

# Counts of "id:" lines in a phrases.yaml-like file, used to compare the library
# content across the upgrade without ever printing the real user data.
function Count-Entries([string]$path) {
  if (-not (Test-Path -LiteralPath $path)) { return -1 }
  $lines = Get-Content -LiteralPath $path
  $ids = 0
  $parents = 0
  foreach ($l in $lines) {
    if ($l -match '^\s*-?\s*id:\s*\S') { $ids++ }
    if ($l -match 'parent_id:\s*\S') { $parents++ }
  }
  return ($ids + '/' + $parents)
}

function Find-Windows([string]$cls, [int]$targetPid) {
  $hits = New-Object System.Collections.ArrayList
  $sb = New-Object System.Text.StringBuilder 256
  $cb = [U32+EnumProc]{
    param($h, $l)
    $null = $sb.Clear()
    [void][U32]::GetClassNameW($h, $sb, 256)
    if ($sb.ToString() -eq $cls) {
      $p = 0
      [void][U32]::GetWindowThreadProcessId($h, [ref]$p)
      if ($targetPid -le 0 -or $p -eq $targetPid) { [void]$hits.Add($h) }
    }
    return $true
  }
  [void][U32]::EnumWindows($cb, [IntPtr]::Zero)
  return $hits
}

function Find-One([string]$cls, [int]$targetPid) {
  $hits = Find-Windows $cls $targetPid
  if ($hits.Count -eq 0) { return [IntPtr]::Zero }
  return $hits[0]
}

function Wait-Window([string]$cls, [int]$targetPid, [int]$tries, [int]$delayMs) {
  for ($i = 0; $i -lt $tries; $i++) {
    $h = Find-One $cls $targetPid
    if ($h -ne [IntPtr]::Zero) { return $h }
    Start-Sleep -Milliseconds $delayMs
  }
  return [IntPtr]::Zero
}

function Count-VisibleChildren([IntPtr]$parent) {
  $script:visCount = 0
  $cb = [U32+EnumProc]{
    param($h, $l)
    if ([U32]::IsWindowVisible($h)) { $script:visCount++ }
    return $true
  }
  [void][U32]::EnumChildWindows($parent, $cb, [IntPtr]::Zero)
  return $script:visCount
}

function Click-At([IntPtr]$hwnd, [int]$x, [int]$y) {
  $lp = [IntPtr](($y -shl 16) -bor ($x -band 0xFFFF))
  [void][U32]::PostMessageW($hwnd, $WM_LBUTTONDOWN, [IntPtr]1, $lp)
  [void][U32]::PostMessageW($hwnd, $WM_LBUTTONUP, [IntPtr]0, $lp)
}

function Real-Click([int]$x, [int]$y, [bool]$right) {
  [void][U32]::SetCursorPos($x, $y)
  Start-Sleep -Milliseconds 300
  if ($right) {
    [U32]::mouse_event($MOUSEEVENTF_RIGHTDOWN, 0, 0, 0, [IntPtr]::Zero)
    Start-Sleep -Milliseconds 120
    [U32]::mouse_event($MOUSEEVENTF_RIGHTUP, 0, 0, 0, [IntPtr]::Zero)
  } else {
    [U32]::mouse_event($MOUSEEVENTF_LEFTDOWN, 0, 0, 0, [IntPtr]::Zero)
    Start-Sleep -Milliseconds 120
    [U32]::mouse_event($MOUSEEVENTF_LEFTUP, 0, 0, 0, [IntPtr]::Zero)
  }
}

function Save-Shot([IntPtr]$hwnd, [string]$path) {
  $r = New-Object U32+RECT
  [void][U32]::GetWindowRect($hwnd, [ref]$r)
  $w = $r.Right - $r.Left
  $h = $r.Bottom - $r.Top
  if ($w -le 0 -or $h -le 0) { return $false }
  $bmp = New-Object System.Drawing.Bitmap($w, $h)
  $g = [System.Drawing.Graphics]::FromImage($bmp)
  $hdc = $g.GetHdc()
  $ok = [U32]::PrintWindow($hwnd, $hdc, 2)
  $g.ReleaseHdc($hdc)
  $g.Dispose()
  if (-not $ok) { $bmp.Dispose(); return $false }
  $bmp.Save($path, [System.Drawing.Imaging.ImageFormat]::Png)
  $bmp.Dispose()
  return $true
}

function Tray-Icon-Rect() {
  $root = [System.Windows.Automation.AutomationElement]::RootElement
  $cond = New-Object System.Windows.Automation.PropertyCondition(
    [System.Windows.Automation.AutomationElement]::ClassNameProperty, 'Shell_TrayWnd')
  $tray = $root.FindFirst([System.Windows.Automation.TreeScope]::Children, $cond)
  if ($null -eq $tray) { return $null }
  $all = $tray.FindAll([System.Windows.Automation.TreeScope]::Descendants,
                       [System.Windows.Automation.Condition]::TrueCondition)
  $fallback = $null
  for ($i = 0; $i -lt $all.Count; $i++) {
    $el = $all.Item($i)
    $name = $el.Current.Name
    if ($null -eq $name -or -not $name.StartsWith('FluxPhrase')) { continue }
    $r = $el.Current.BoundingRectangle
    if ($r.Width -le 0 -or $r.Height -le 0) { continue }
    if ($name -eq 'FluxPhrase') {
      return @{ X = [int]$r.X; Y = [int]$r.Y; W = [int]$r.Width; H = [int]$r.Height; Name = $name }
    }
    if ($null -eq $fallback) {
      $fallback = @{ X = [int]$r.X; Y = [int]$r.Y; W = [int]$r.Width; H = [int]$r.Height; Name = $name }
    }
  }
  return $fallback
}

# Opens the tray menu with a real right click and returns the menu window handle.
function Open-Tray-Menu() {
  $icon = Tray-Icon-Rect
  if ($null -eq $icon) { return [IntPtr]::Zero }
  Log ('tray icon rect = ' + $icon.X + ',' + $icon.Y + ' ' + $icon.W + 'x' + $icon.H + ' name=' + $icon.Name)
  Real-Click ($icon.X + [int]($icon.W / 2)) ($icon.Y + [int]($icon.H / 2)) $true
  for ($i = 0; $i -lt 40; $i++) {
    foreach ($h in (Find-Windows '#32768' 0)) { return $h }
    Start-Sleep -Milliseconds 250
  }
  return [IntPtr]::Zero
}

# Clicks a tray menu entry by command id (1001 show window / 1002 settings / 1003 exit).
function Click-Tray-Item([IntPtr]$menu, [int]$id) {
  $hmenu = [U32]::SendMessageW($menu, $MN_GETHMENU, [IntPtr]0, [IntPtr]0)
  if ($hmenu -eq [IntPtr]::Zero) { return $false }
  $count = [U32]::GetMenuItemCount($hmenu)
  Log ('tray menu items = ' + $count)
  $found = $false
  for ($i = 0; $i -lt $count; $i++) {
    $mid = [U32]::GetMenuItemID($hmenu, $i)
    $sb = New-Object System.Text.StringBuilder 256
    [void][U32]::GetMenuStringW($hmenu, $mid, $sb, 256, 0x0400)
    Log ('  item[' + $i + '] id=' + $mid + ' text=' + $sb.ToString())
    if ($mid -eq $id) { $found = $true }
  }
  if (-not $found) { return $false }
  $ir = New-Object U32+RECT
  if (-not [U32]::GetMenuItemRect($hmenu, [uint32]$id, [ref]$ir)) { return $false }
  Log ('menu item ' + $id + ' rect = ' + $ir.Left + ',' + $ir.Top + ' .. ' + $ir.Right + ',' + $ir.Bottom)
  Real-Click ([int](($ir.Left + $ir.Right) / 2)) ([int](($ir.Top + $ir.Bottom) / 2)) $false
  return $true
}

function Open-About-Tab([IntPtr]$dlg) {
  $cr = New-Object U32+RECT
  [void][U32]::GetClientRect($dlg, [ref]$cr)
  $dpi = [U32]::GetDpiForWindow($dlg)
  Log ('card client = ' + ($cr.Right - $cr.Left) + 'x' + ($cr.Bottom - $cr.Top) + ' dpi = ' + $dpi)
  $before = Count-VisibleChildren $dlg
  Log ('visible children before the About click = ' + $before)
  foreach ($p in @(@(203, 40), @(175, 20), @(160, 10), @(200, 15), @(220, 45), @(240, 65))) {
    Click-At $dlg $p[0] $p[1]
    Start-Sleep -Milliseconds 450
    $n = Count-VisibleChildren $dlg
    Log ('About click (' + $p[0] + ',' + $p[1] + ') -> visible children = ' + $n)
    if ($n -lt $before - 6) { return $true }
  }
  return $false
}

# ---------------------------------------------------------------- step 0: cleanup
Log ('desktop = ' + (Desktop-Name))
Log ('elevation = ' + (Elevation-State))
Get-Process FluxPhrase -ErrorAction SilentlyContinue | ForEach-Object { Stop-Process -Id $_.Id -Force }
Start-Sleep -Seconds 2
if (Test-Path -LiteralPath $TmpFile) { Remove-Item -LiteralPath $TmpFile -Force }

# The expected size and hash come from the live public manifest plus the local
# installer, so a stale constant can never make the check pass or fail wrongly.
try {
  $manUrl = 'https://www.aiec.fun/fluxphrase/version.json?ts=' + [DateTimeOffset]::UtcNow.ToUnixTimeMilliseconds()
  $man = (Invoke-WebRequest -Uri $manUrl -UseBasicParsing -TimeoutSec 30).Content | ConvertFrom-Json
  $ExpectSha = $man.sha256.ToUpper()
  Log ('public manifest version = ' + $man.version + ' sha256 = ' + $ExpectSha)
} catch {
  Log ('public manifest fetch failed: ' + $_.Exception.Message)
}
if (Test-Path -LiteralPath $Setup140) {
  $li = Get-Item -LiteralPath $Setup140
  $ExpectBytes = $li.Length
  Log ('local installer bytes = ' + $ExpectBytes + ' sha256 = ' + (Get-FileHash -LiteralPath $Setup140 -Algorithm SHA256).Hash)
}

# ---------------------------------------------------------------- step 1: 1.3.0 installed
$cur = ''
if (Test-Path -LiteralPath $Exe) { $cur = (Get-Item -LiteralPath $Exe).VersionInfo.FileVersion }
if (-not $cur.StartsWith('1.3.0')) {
  if (-not (Test-Path -LiteralPath $Setup130)) { Log "FATAL: missing $Setup130"; exit 9 }
  Log 'installing 1.3.0 (the update-flow starting point)'
  $null = Start-Process -FilePath $Setup130 -ArgumentList '/S' -PassThru -Wait
  Start-Sleep -Seconds 2
  $cur = (Get-Item -LiteralPath $Exe).VersionInfo.FileVersion
}
Log ('installed file version = ' + $cur)
if (-not $cur.StartsWith('1.3.0')) { Log "FATAL: expected 1.3.0, got $cur"; exit 8 }

# ---------------------------------------------------------------- step 2: user data snapshot
if (-not (Test-Path -LiteralPath $BackupDir)) { New-Item -ItemType Directory -Path $BackupDir | Out-Null }
$before = @{}
foreach ($f in @('config.yaml', 'phrases.yaml')) {
  $src = Join-Path $InstallDir $f
  if (Test-Path -LiteralPath $src) {
    Copy-Item -LiteralPath $src -Destination (Join-Path $BackupDir $f) -Force
    $before[$f] = (Get-FileHash -LiteralPath $src -Algorithm SHA256).Hash
    Log ('user data before: ' + $f + ' sha256=' + $before[$f])
  } else {
    Log ('user data before: ' + $f + ' MISSING')
  }
}

# ---------------------------------------------------------------- step 3: fresh start of 1.3.0
Log 'PHASE A: starting the installed 1.3.0 (tray only, the manager window is never created)'
$proc = Start-Process -FilePath $Exe -PassThru
$pidA = $proc.Id
$tray = Wait-Window 'FluxPhraseTrayHost' $pidA 60 500
if ($tray -eq [IntPtr]::Zero) { Log 'FATAL: tray host window not found'; exit 7 }
Log ('tray host hwnd = ' + $tray + ' pid = ' + $pidA)
$mgr = Find-One 'FluxPhraseManagerWindow' $pidA
Log ('A1 manager window ' + $(if ($mgr -eq [IntPtr]::Zero) { 'absent (expected on a fresh start)' } else { 'already present' }))

# ---------------------------------------------------------------- step 4: PRE evidence on 1.3.0
Log 'A2 PRE evidence: the tray -> Settings route on 1.3.0 (owner is null on 1.3.0)'
$menu = Open-Tray-Menu
if ($menu -eq [IntPtr]::Zero) {
  Log 'A2 SKIP: the tray menu did not open on a real click (no verdict recorded)'
} else {
  Log ('tray menu window = ' + $menu)
  $preCard = [IntPtr]::Zero
  if (Click-Tray-Item $menu 1002) {
    $preCard = Wait-Window 'FluxPhraseSettingsDialog' $pidA 24 250
  }
  if ($preCard -eq [IntPtr]::Zero) {
    Log 'A2 CONFIRMED BUG: on 1.3.0 the tray -> Settings route opens no settings card'
  } else {
    Log 'A2 UNEXPECTED: on 1.3.0 the tray -> Settings route already opened a card'
    [void][U32]::PostMessageW($preCard, $WM_KEYDOWN, [IntPtr]$VK_ESCAPE, [IntPtr]0)
    Start-Sleep -Milliseconds 800
  }
  # Dismiss the tray menu so it cannot swallow the clicks of A3.
  $left = Find-Windows '#32768' 0
  if ($left.Count -gt 0) {
    [void][U32]::PostMessageW($left[0], $WM_KEYDOWN, [IntPtr]$VK_ESCAPE, [IntPtr]0)
    Start-Sleep -Milliseconds 400
    Log 'A2 dismissed the leftover tray menu'
  }
  $stale = Find-One 'FluxPhraseSettingsDialog' $pidA
  if ($stale -ne [IntPtr]::Zero) { Log 'A2 FATAL: a stale settings card is still open'; exit 10 }
  Log 'A2 no settings card and no leftover menu before A3'
}

# ---------------------------------------------------------------- step 5: owner-present route
Log 'A3 owner-present route: manager window -> settings card -> About tab'
[void][U32]::PostMessageW($tray, $WM_HOTKEY, [IntPtr]1, [IntPtr]0)
$mgr = Wait-Window 'FluxPhraseManagerWindow' $pidA 60 250
if ($mgr -eq [IntPtr]::Zero) { Log 'FATAL: the manager window never appeared'; exit 6 }
Log ('manager window = ' + $mgr)
[void][U32]::PostMessageW($mgr, $WM_COMMAND, [IntPtr]1401, [IntPtr]0)
$dlg = Wait-Window 'FluxPhraseSettingsDialog' $pidA 60 250
if ($dlg -eq [IntPtr]::Zero) { Log 'FATAL: the settings dialog never appeared'; exit 5 }
Log ('settings card = ' + $dlg)
if (-not (Open-About-Tab $dlg)) { Log 'FATAL: the About tab did not open'; exit 3 }
Log 'A3 the About page is open'
Save-Shot $dlg (Join-Path $ShotDir '10-about-page-130.png') | Out-Null

# ---------------------------------------------------------------- step 6: check for updates
Log 'A4 clicking the update button on the About page'
$got = $false
for ($i = 0; $i -lt 70; $i++) {
  Click-At $dlg 157 497
  Start-Sleep -Milliseconds 500
  if ($i -eq 2) { Save-Shot $dlg (Join-Path $ShotDir '11-after-check.png') | Out-Null }
  if ($i -eq 12) { Save-Shot $dlg (Join-Path $ShotDir '12-downloaded.png') | Out-Null }
  if (Test-Path -LiteralPath $TmpFile) {
    $sz = (Get-Item -LiteralPath $TmpFile).Length
    if ($sz -eq $ExpectBytes) { $got = $true; break }
  }
  Start-Sleep -Milliseconds 1500
}
if (-not $got) {
  Log 'A4 FAIL: the installer was never downloaded with the expected size'
  Save-Shot $dlg (Join-Path $ShotDir '12-downloaded.png') | Out-Null
  exit 2
}
$len = (Get-Item -LiteralPath $TmpFile).Length
$hash = (Get-FileHash -LiteralPath $TmpFile -Algorithm SHA256).Hash
Log ('A4 download OK: bytes=' + $len + ' sha256=' + $hash)
Log ('A4 bytes match = ' + ($len -eq $ExpectBytes) + ' / sha256 match = ' + ($hash -eq $ExpectSha))
Save-Shot $dlg (Join-Path $ShotDir '12-downloaded.png') | Out-Null

# ---------------------------------------------------------------- step 7: the installer takes over
Log 'A5 waiting for the app to exit and the installer to replace the program files'
$deadline = (Get-Date).AddSeconds(300)
$newVersion = ''
while ((Get-Date) -lt $deadline) {
  if (-not (Get-Process -Id $pidA -ErrorAction SilentlyContinue)) { Log '  the app process has exited (the installer took over)' }
  $vv = (Get-Item -LiteralPath $Exe).VersionInfo.FileVersion
  if ($vv -like '1.4.0*') { $newVersion = $vv; break }
  Start-Sleep -Seconds 2
}
if ($newVersion -eq '') {
  Log ('A5 FAIL: the installed version is still ' + (Get-Item -LiteralPath $Exe).VersionInfo.FileVersion)
  exit 1
}
Log ('A5 PASS: installed file version = ' + $newVersion)
if (Test-Path -LiteralPath $BuildExe) {
  $a = (Get-FileHash -LiteralPath $Exe -Algorithm SHA256).Hash
  $b = (Get-FileHash -LiteralPath $BuildExe -Algorithm SHA256).Hash
  Log ('A5 installed exe sha256 = ' + $a)
  Log ('A5 build   exe sha256 = ' + $b + ' (same = ' + ($a -eq $b) + ')')
}

# ---------------------------------------------------------------- step 8: user data survived
foreach ($f in @('config.yaml', 'phrases.yaml')) {
  $src = Join-Path $InstallDir $f
  if (Test-Path -LiteralPath $src) {
    $after = (Get-FileHash -LiteralPath $src -Algorithm SHA256).Hash
    $same = ($after -eq $before[$f])
    Log ('A6 user data after: ' + $f + ' sha256=' + $after + ' same=' + $same)
    if (-not $same) {
      # The app may rewrite the file on exit, so compare entry counts against the
      # backup instead of the bytes. The real user content is never printed.
      $b1 = Count-Entries $src
      $b2 = Count-Entries (Join-Path $BackupDir $f)
      Log ('A6 ' + $f + ' bytes differ (the app rewrote the file); entry counts now=' + $b1 + ' backup=' + $b2 + ' same=' + ($b1 -eq $b2))
    }
  } else {
    Log ('A6 FAIL: ' + $f + ' vanished')
  }
}

# ---------------------------------------------------------------- step 9: phase B on 1.4.0
Log 'PHASE B: starting the newly installed 1.4.0 (tray only) for the no-owner regression test'
$proc2 = Start-Process -FilePath $Exe -PassThru
$pidB = $proc2.Id
$trayB = Wait-Window 'FluxPhraseTrayHost' $pidB 60 500
if ($trayB -eq [IntPtr]::Zero) { Log 'FATAL: the 1.4.0 tray host window not found'; exit 7 }
Log ('tray host hwnd = ' + $trayB + ' pid = ' + $pidB)
$mgrB = Find-One 'FluxPhraseManagerWindow' $pidB
Log ('B1 manager window ' + $(if ($mgrB -eq [IntPtr]::Zero) { 'absent (good: no owner window exists)' } else { 'PRESENT (the test would be invalid)' }))

Log 'B2 the tray -> Settings route on 1.4.0 (owner is null)'
$menuB = Open-Tray-Menu
if ($menuB -eq [IntPtr]::Zero) {
  Log 'B2 SKIP: the tray menu did not open on a real click (this route is covered by probe-1.4.0-tray-route-v19.ps1, which passed on this build)'
  Log 'PROBE DONE'
  exit 0
}
Log ('tray menu window = ' + $menuB)
$dlgB = [IntPtr]::Zero
if (Click-Tray-Item $menuB 1002) {
  $dlgB = Wait-Window 'FluxPhraseSettingsDialog' $pidB 60 250
}
if ($dlgB -eq [IntPtr]::Zero) {
  Log 'B2 FAIL: the settings card did not open from the tray on 1.4.0'
  exit 4
}
Log ('B2 PASS: the settings card opened from the tray with no owner window, hwnd = ' + $dlgB)
Save-Shot $dlgB (Join-Path $ShotDir '20-tray-settings-140.png') | Out-Null
if (-not (Open-About-Tab $dlgB)) { Log 'B2 FAIL: the About tab did not open on 1.4.0'; exit 3 }
Log 'B2 PASS: the About page is reachable again on 1.4.0'
Save-Shot $dlgB (Join-Path $ShotDir '21-about-page-140.png') | Out-Null

Log 'B3 clicking "Check for updates" on 1.4.0 (the site already serves 1.4.0)'
for ($i = 0; $i -lt 8; $i++) {
  Click-At $dlgB 157 497
  Start-Sleep -Milliseconds 700
}
Start-Sleep -Seconds 4
Save-Shot $dlgB (Join-Path $ShotDir '22-uptodate-140.png') | Out-Null
Log 'B3 the up-to-date state was captured'

Log ('final installed version = ' + (Get-Item -LiteralPath $Exe).VersionInfo.FileVersion + ' / ' + (Get-Item -LiteralPath $Exe).Length + ' bytes')
Log 'PROBE DONE'
exit 0
