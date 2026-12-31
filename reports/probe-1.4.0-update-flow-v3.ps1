# FluxPhrase 1.4.0 update-flow probe v3 (pure ASCII on purpose: Windows PowerShell
# 5.1 reads a BOM-less .ps1 as ANSI, so any non-ASCII byte here would break parsing).
#
# What it proves, in one real-machine run:
#   T1  fresh start (tray only, manager window never created)
#       -> real click on the notification-area icon -> tray menu -> "Settings"
#       -> the settings card opens even though the app has no owner window
#       (regression for the null-owner bug that made "About" unreachable on a
#        fresh install)
#   T2  About tab -> "Check for updates" -> download -> SHA-256 -> installer
#       -> app exits -> program files replaced by 1.4.0
#   T3  user data (config.yaml / phrases.yaml) survives the upgrade byte-identical
#   T4  screenshots of the About page and the settings card
#
# Probe lessons baked in (see reports\diag-tab-hit.txt and diag-settings-click.txt):
#   * the probe process must be Per-Monitor-V2 DPI aware, otherwise the posted
#     click coordinates land in the wrong space and the card never reacts;
#   * the About tab is reachable at client x 160..250, y 10..75 (physical px);
#   * the card's page state is read from its visible child count: settings page
#     = 15 visible children, about page = 2 (save/cancel only);
#   * the tray menu only appears when the icon is clicked for real, so T1 uses a
#     real right click on the UIA-located notification-area icon and a real
#     click on the menu item.
#
# Usage: powershell -ExecutionPolicy Bypass -File reports\probe-1.4.0-update-flow-v3.ps1

$ErrorActionPreference = 'Stop'
$Root = 'F:\soft\00selfmade\fluxphrase'
$LogPath = Join-Path $Root 'reports\release-v1.4.0-update-flow-v3.txt'
$ShotDir = Join-Path $Root 'reports\shots-1.4.0'
$InstallDir = 'D:\Program Files\FluxPhrase'
$Exe = Join-Path $InstallDir 'FluxPhrase.exe'
$Setup130 = Join-Path $Root 'release\FluxPhrase-1.3.0-setup.exe'
$Setup140 = Join-Path $Root 'release\FluxPhrase-1.4.0-setup.exe'
$BackupDir = Join-Path $env:TEMP 'FluxPhrase-1.4.0-userdata-backup'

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
  [DllImport("user32.dll")] public static extern bool ClientToScreen(IntPtr h, ref POINT p);
  [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr hdc, uint flags);
  [DllImport("user32.dll")] public static extern IntPtr GetDC(IntPtr h);
  [DllImport("user32.dll")] public static extern int ReleaseDC(IntPtr h, IntPtr hdc);
  [DllImport("user32.dll")] public static extern bool SetProcessDpiAwarenessContext(IntPtr v);
  [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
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
  [StructLayout(LayoutKind.Sequential)] public struct RECT { public int Left, Top, Right, Bottom; }
  [StructLayout(LayoutKind.Sequential)] public struct POINT { public int X, Y; }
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
$WM_APP1 = 0x0401
$WM_RBUTTONUP = 0x0205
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
  Start-Sleep -Milliseconds 250
  if ($right) {
    [U32]::mouse_event($MOUSEEVENTF_RIGHTDOWN, 0, 0, 0, [IntPtr]::Zero)
    Start-Sleep -Milliseconds 80
    [U32]::mouse_event($MOUSEEVENTF_RIGHTUP, 0, 0, 0, [IntPtr]::Zero)
  } else {
    [U32]::mouse_event($MOUSEEVENTF_LEFTDOWN, 0, 0, 0, [IntPtr]::Zero)
    Start-Sleep -Milliseconds 80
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
  for ($i = 0; $i -lt $all.Count; $i++) {
    $el = $all.Item($i)
    $name = $el.Current.Name
    if ($null -ne $name -and $name.StartsWith('FluxPhrase')) {
      $r = $el.Current.BoundingRectangle
      return @{ X = [int]$r.X; Y = [int]$r.Y; W = [int]$r.Width; H = [int]$r.Height; Name = $name }
    }
  }
  return $null
}

# ---------------------------------------------------------------- step 0: cleanup
Log ('desktop=' + (Desktop-Name))
Get-Process FluxPhrase -ErrorAction SilentlyContinue | ForEach-Object { Stop-Process -Id $_.Id -Force }
Start-Sleep -Seconds 1

# ---------------------------------------------------------------- step 1: 1.3.0 installed
$cur = ''
if (Test-Path -LiteralPath $Exe) { $cur = (Get-Item -LiteralPath $Exe).VersionInfo.FileVersion }
if (-not $cur.StartsWith('1.3.0')) {
  if (-not (Test-Path -LiteralPath $Setup130)) { Log "FATAL: missing $Setup130"; exit 9 }
  Log 'installing 1.3.0 (the update-flow starting point)'
  $null = Start-Process -FilePath $Setup130 -ArgumentList '/S' -PassThru -Wait
  $cur = (Get-Item -LiteralPath $Exe).VersionInfo.FileVersion
}
Log ('installed file version = ' + $cur)
if (-not $cur.StartsWith('1.3.0')) { Log "FATAL: expected 1.3.0, got $cur"; exit 8 }

# ---------------------------------------------------------------- step 2: back up user data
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

# ---------------------------------------------------------------- step 3: fresh start
Log 'starting the installed app with no --data-dir (manager window is never created)'
$proc = Start-Process -FilePath $Exe -PassThru
$pid1 = $proc.Id
$tray = [IntPtr]::Zero
for ($i = 0; $i -lt 60; $i++) {
  $tray = Find-One 'FluxPhraseTrayHost' $pid1
  if ($tray -ne [IntPtr]::Zero) { break }
  Start-Sleep -Milliseconds 500
}
if ($tray -eq [IntPtr]::Zero) { Log 'FATAL: tray host window not found'; exit 7 }
Log ('tray host hwnd = ' + $tray + ' pid = ' + $pid1)
$mgr = Find-One 'FluxPhraseManagerWindow' $pid1
Log ('T1 pre-check: manager window ' + $(if ($mgr -eq [IntPtr]::Zero) { 'absent (expected on a fresh start)' } else { 'already present' }))

# ---------------------------------------------------------------- step 4: tray menu -> Settings
$dlg = [IntPtr]::Zero
$icon = Tray-Icon-Rect
if ($null -eq $icon) {
  Log 'T1: notification-area icon not found through UIA'
} else {
  Log ('T1: tray icon rect = ' + $icon.X + ',' + $icon.Y + ' ' + $icon.W + 'x' + $icon.H + ' name=' + $icon.Name)
  Real-Click ($icon.X + [int]($icon.W / 2)) ($icon.Y + [int]($icon.H / 2)) $true
  $menu = [IntPtr]::Zero
  for ($i = 0; $i -lt 40; $i++) {
    foreach ($h in (Find-Windows '#32768' 0)) { $menu = $h; break }
    if ($menu -ne [IntPtr]::Zero) { break }
    Start-Sleep -Milliseconds 250
  }
  if ($menu -eq [IntPtr]::Zero) {
    Log 'T1 FAIL: no tray menu window after a real click on the tray icon'
  } else {
    Log ('tray menu window = ' + $menu)
    $hmenu = [U32]::SendMessageW($menu, $MN_GETHMENU, [IntPtr]0, [IntPtr]0)
    $count = [U32]::GetMenuItemCount($hmenu)
    Log ('tray menu items = ' + $count)
    $target = 0
    for ($i = 0; $i -lt $count; $i++) {
      $id = [U32]::GetMenuItemID($hmenu, $i)
      $sb = New-Object System.Text.StringBuilder 256
      [void][U32]::GetMenuStringW($hmenu, $id, $sb, 256, 0x0400)
      Log ('  item[' + $i + '] id=' + $id + ' text=' + $sb.ToString())
      if ($id -eq 1002) { $target = $id }
    }
    if ($target -eq 0) {
      Log 'T1 FAIL: the tray menu has no Settings entry (id 1002)'
    } else {
      $ir = New-Object U32+RECT
      if ([U32]::GetMenuItemRect($hmenu, [uint32]$target, [ref]$ir)) {
        Log ('settings menu item rect = ' + $ir.Left + ',' + $ir.Top + ' .. ' + $ir.Right + ',' + $ir.Bottom)
        Real-Click ([int](($ir.Left + $ir.Right) / 2)) ([int](($ir.Top + $ir.Bottom) / 2)) $false
      } else {
        Log 'T1: GetMenuItemRect failed, falling back to a posted click on the menu'
        Click-At $menu 20 40
      }
      for ($i = 0; $i -lt 40; $i++) {
        $dlg = Find-One 'FluxPhraseSettingsDialog' $pid1
        if ($dlg -ne [IntPtr]::Zero) { break }
        Start-Sleep -Milliseconds 250
      }
    }
  }
}

if ($dlg -ne [IntPtr]::Zero) {
  Log ('T1 PASS: the settings card opened from the tray (no owner window), hwnd = ' + $dlg)
} else {
  Log 'T1 FAIL: no settings card after the tray route'
  Log 'fallback: WM_HOTKEY -> manager window -> WM_COMMAND 1401 -> settings card'
  [void][U32]::PostMessageW($tray, $WM_HOTKEY, [IntPtr]1, [IntPtr]0)
  $mgr = [IntPtr]::Zero
  for ($i = 0; $i -lt 40; $i++) {
    $mgr = Find-One 'FluxPhraseManagerWindow' $pid1
    if ($mgr -ne [IntPtr]::Zero) { break }
    Start-Sleep -Milliseconds 250
  }
  if ($mgr -eq [IntPtr]::Zero) { Log 'FATAL: manager window never appeared'; exit 6 }
  [void][U32]::PostMessageW($mgr, $WM_COMMAND, [IntPtr]1401, [IntPtr]0)
  for ($i = 0; $i -lt 40; $i++) {
    $dlg = Find-One 'FluxPhraseSettingsDialog' $pid1
    if ($dlg -ne [IntPtr]::Zero) { break }
    Start-Sleep -Milliseconds 250
  }
  if ($dlg -eq [IntPtr]::Zero) { Log 'FATAL: settings dialog never appeared'; exit 5 }
  Log ('fallback route OK (owner window present), settings card = ' + $dlg + ' -> T1 stays unverified')
}

# ---------------------------------------------------------------- step 5: About tab
$cr = New-Object U32+RECT
[void][U32]::GetClientRect($dlg, [ref]$cr)
$dpi = [U32]::GetDpiForWindow($dlg)
Log ('card client = ' + ($cr.Right - $cr.Left) + 'x' + ($cr.Bottom - $cr.Top) + ' dpi = ' + $dpi)
$visBefore = Count-VisibleChildren $dlg
Log ('visible children before the About click = ' + $visBefore)

$aboutHit = $false
foreach ($p in @(@(203, 40), @(200, 15), @(220, 45))) {
  Click-At $dlg $p[0] $p[1]
  Start-Sleep -Milliseconds 400
  $n = Count-VisibleChildren $dlg
  Log ('About click (' + $p[0] + ',' + $p[1] + ') -> visible children = ' + $n)
  if ($n -lt $visBefore - 6) { $aboutHit = $true; break }
}
if (-not $aboutHit) { Log 'FATAL: the About tab did not open'; exit 3 }
Log 'About page is open'
Save-Shot $dlg (Join-Path $ShotDir '10-about-page.png') | Out-Null

# ---------------------------------------------------------------- step 6: check for updates
$tmpDir = Join-Path $env:TEMP 'FluxPhrase-update'
$tmpFile = Join-Path $tmpDir 'FluxPhrase-1.4.0-setup.exe'
if (Test-Path -LiteralPath $tmpFile) { Remove-Item -LiteralPath $tmpFile -Force }
$updX = 157
$updY = 497
$got = $false
for ($i = 0; $i -lt 60; $i++) {
  Click-At $dlg $updX $updY
  Start-Sleep -Milliseconds 400
  if ($i -eq 2) { Save-Shot $dlg (Join-Path $ShotDir '11-after-check.png') | Out-Null }
  if (Test-Path -LiteralPath $tmpFile) { $got = $true; break }
  Start-Sleep -Seconds 2
}
if (-not $got) {
  Log 'T2 FAIL: the installer was never downloaded'
  Save-Shot $dlg (Join-Path $ShotDir '11-after-check.png') | Out-Null
  exit 2
}
$len = (Get-Item -LiteralPath $tmpFile).Length
$hash = (Get-FileHash -LiteralPath $tmpFile -Algorithm SHA256).Hash
Log ('T2 download OK: bytes=' + $len + ' sha256=' + $hash)
Save-Shot $dlg (Join-Path $ShotDir '12-downloaded.png') | Out-Null

# ---------------------------------------------------------------- step 7: app exits, files replaced
Log 'waiting for the app to exit and the installer to replace the program files'
$deadline = (Get-Date).AddSeconds(240)
$newVersion = ''
while ((Get-Date) -lt $deadline) {
  if (-not (Get-Process -Id $pid1 -ErrorAction SilentlyContinue)) { Log 'app process exited (installer took over)' }
  $vv = (Get-Item -LiteralPath $Exe).VersionInfo.FileVersion
  if ($vv -like '1.4.0*') { $newVersion = $vv; break }
  Start-Sleep -Seconds 2
}
if ($newVersion -eq '') {
  Log ('T2 FAIL: installed version is still ' + (Get-Item -LiteralPath $Exe).VersionInfo.FileVersion)
  exit 1
}
Log ('T2 PASS: installed file version is now ' + $newVersion)

# ---------------------------------------------------------------- step 8: user data survived
foreach ($f in @('config.yaml', 'phrases.yaml')) {
  $src = Join-Path $InstallDir $f
  if (Test-Path -LiteralPath $src) {
    $after = (Get-FileHash -LiteralPath $src -Algorithm SHA256).Hash
    Log ('user data after: ' + $f + ' sha256=' + $after + ' same=' + ($after -eq $before[$f]))
  } else {
    Log ('T3 FAIL: ' + $f + ' vanished')
  }
}

Log ('final: ' + (Get-Item -LiteralPath $Exe).VersionInfo.FileVersion + ' / ' + (Get-Item -LiteralPath $Exe).Length + ' bytes')
Log 'PROBE DONE'
exit 0
