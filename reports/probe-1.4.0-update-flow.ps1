# FluxPhrase 1.4.0 update-flow probe (pure ASCII on purpose: Windows PowerShell 5.1
# reads BOM-less .ps1 as ANSI, so any non-ASCII byte here would break parsing).
#
# What it proves, in one real-machine run:
#   T1  fresh start (tray only, manager window never created)
#       -> tray "Settings" opens the settings card  (regression for the null-owner bug)
#   T2  About tab -> "Check for updates" -> "Update"
#       -> installer downloaded to %TEMP%\FluxPhrase-update, SHA-256 verified,
#          installer launched, app exited, program files replaced by 1.4.0
#   T3  user data (config.yaml / phrases.yaml) survives the upgrade byte-identical
#   T4  screenshots of the About page for visual review
#
# Tray menu note: the app pops its tray menu with SetForegroundWindow on a HIDDEN
# window, so the menu cannot take the foreground and flashes away when the callback
# is delivered programmatically. The probe therefore attaches the app's UI thread to
# the foreground thread (AttachThreadInput) before posting the tray callback, and
# drives the menu with the keyboard (VK_DOWN / VK_RETURN) the way a user would.
#
# Usage: powershell -ExecutionPolicy Bypass -File reports\probe-1.4.0-update-flow.ps1

$ErrorActionPreference = 'Stop'
$Root = 'F:\soft\00selfmade\fluxphrase'
$LogPath = Join-Path $Root 'reports\release-v1.4.0-update-flow.txt'
$ShotDir = Join-Path $Root 'reports\shots-1.4.0'
$InstallDir = 'D:\Program Files\FluxPhrase'
$Exe = Join-Path $InstallDir 'FluxPhrase.exe'
$Setup130 = Join-Path $Root 'release\FluxPhrase-1.3.0-setup.exe'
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
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetClassNameW(IntPtr h, StringBuilder s, int n);
  [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
  [DllImport("user32.dll")] public static extern bool IsWindow(IntPtr h);
  [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
  [DllImport("user32.dll")] public static extern IntPtr SendMessageW(IntPtr h, uint m, IntPtr w, IntPtr l);
  [DllImport("user32.dll")] public static extern bool PostMessageW(IntPtr h, uint m, IntPtr w, IntPtr l);
  [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
  [DllImport("user32.dll")] public static extern int GetDpiForWindow(IntPtr h);
  [DllImport("user32.dll")] public static extern int GetMenuItemCount(IntPtr m);
  [DllImport("user32.dll")] public static extern int GetMenuItemID(IntPtr m, int pos);
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetMenuStringW(IntPtr m, int id, StringBuilder s, int n, uint flag);
  [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr hdc, uint flags);
  [DllImport("user32.dll")] public static extern IntPtr GetDC(IntPtr h);
  [DllImport("user32.dll")] public static extern int ReleaseDC(IntPtr h, IntPtr hdc);
  [DllImport("user32.dll")] public static extern IntPtr GetThreadDesktop(uint tid);
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern bool GetUserObjectInformationW(IntPtr h, int idx, StringBuilder buf, int n, out int len);
  [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
  [DllImport("user32.dll")] public static extern bool AttachThreadInput(uint a, uint b, bool attach);
  [DllImport("kernel32.dll")] public static extern uint GetCurrentThreadId();
  [StructLayout(LayoutKind.Sequential)] public struct RECT { public int Left, Top, Right, Bottom; }
}
"@
Add-Type -AssemblyName System.Drawing

$WM_COMMAND = 0x0111
$WM_LBUTTONDOWN = 0x0201
$WM_LBUTTONUP = 0x0202
$WM_KEYDOWN = 0x0100
$WM_HOTKEY = 0x0312
$WM_APP1 = 0x0401
$WM_RBUTTONUP = 0x0205
$MN_GETHMENU = 0x01E1
$VK_DOWN = 0x28
$VK_RETURN = 0x0D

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

function Click-At([IntPtr]$hwnd, [int]$x, [int]$y) {
  $lp = [IntPtr](($y -shl 16) -bor ($x -band 0xFFFF))
  [void][U32]::PostMessageW($hwnd, $WM_LBUTTONDOWN, [IntPtr]1, $lp)
  [void][U32]::PostMessageW($hwnd, $WM_LBUTTONUP, [IntPtr]0, $lp)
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

function Desktop-Name() {
  $tid = [U32]::GetCurrentThreadId()
  $hd = [U32]::GetThreadDesktop($tid)
  $sb = New-Object System.Text.StringBuilder 256
  $len = 0
  if (-not [U32]::GetUserObjectInformationW($hd, 2, $sb, 256, [ref]$len)) { return '<unknown>' }
  return $sb.ToString()
}

# ---------------------------------------------------------------- step 0: cleanup
Log ('desktop=' + (Desktop-Name))
Get-Process FluxPhrase -ErrorAction SilentlyContinue | ForEach-Object { Stop-Process -Id $_.Id -Force }
Start-Sleep -Seconds 1

# ---------------------------------------------------------------- step 1: 1.3.0 installed
$cur = (Get-Item -LiteralPath $Exe).VersionInfo.FileVersion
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
# Attach the app's UI thread to the foreground thread so the app's SetForegroundWindow
# on its hidden tray window actually succeeds and the menu can stay up.
$appTid = [U32]::GetWindowThreadProcessId($tray, [ref]([uint32]0))
$fg = [U32]::GetForegroundWindow()
$fgTid = [U32]::GetWindowThreadProcessId($fg, [ref]([uint32]0))
$attached = [U32]::AttachThreadInput($appTid, $fgTid, $true)
Log ("AttachThreadInput(app=$appTid, fg=$fgTid) = $attached")

[void][U32]::PostMessageW($tray, $WM_APP1, [IntPtr]0, [IntPtr]$WM_RBUTTONUP)
$menu = [IntPtr]::Zero
for ($i = 0; $i -lt 40; $i++) {
  foreach ($h in (Find-Windows '#32768' 0)) { $menu = $h; break }
  if ($menu -ne [IntPtr]::Zero) { break }
  Start-Sleep -Milliseconds 250
}
if ($menu -eq [IntPtr]::Zero) { Log 'T1 FAIL: tray menu window never appeared'; }
else {
  Log ('tray menu window = ' + $menu)
  $hmenu = [U32]::SendMessageW($menu, $MN_GETHMENU, [IntPtr]0, [IntPtr]0)
  $count = [U32]::GetMenuItemCount($hmenu)
  Log ('tray menu items = ' + $count)
  for ($i = 0; $i -lt $count; $i++) {
    $id = [U32]::GetMenuItemID($hmenu, $i)
    $sb = New-Object System.Text.StringBuilder 256
    [void][U32]::GetMenuStringW($hmenu, $id, $sb, 256, 0x0400)
    Log ('  item[' + $i + '] id=' + $id + ' text=' + $sb.ToString())
  }
  # pick the second entry (Settings, id 1002) with the keyboard, like a user would
  [void][U32]::PostMessageW($menu, $WM_KEYDOWN, [IntPtr]$VK_DOWN, [IntPtr]0)
  Start-Sleep -Milliseconds 300
  [void][U32]::PostMessageW($menu, $WM_KEYDOWN, [IntPtr]$VK_RETURN, [IntPtr]0)
}

$dlg = [IntPtr]::Zero
for ($i = 0; $i -lt 40; $i++) {
  $dlg = Find-One 'FluxPhraseSettingsDialog' $pid1
  if ($dlg -ne [IntPtr]::Zero) { break }
  Start-Sleep -Milliseconds 250
}
if ($dlg -ne [IntPtr]::Zero) {
  Log ('T1 PASS: settings dialog opened from the tray, hwnd = ' + $dlg)
} else {
  Log 'T1 FAIL: no settings dialog after the tray route'
}

# ---------------------------------------------------------------- step 4b: fallback route
if ($dlg -eq [IntPtr]::Zero) {
  Log 'fallback: WM_HOTKEY -> manager window -> WM_COMMAND 1401 -> settings dialog'
  [void][U32]::PostMessageW($tray, $WM_HOTKEY, [IntPtr]1, [IntPtr]0)
  $mgr = [IntPtr]::Zero
  for ($i = 0; $i -lt 40; $i++) {
    $mgr = Find-One 'FluxPhraseManagerWindow' $pid1
    if ($mgr -ne [IntPtr]::Zero) { break }
    Start-Sleep -Milliseconds 250
  }
  if ($mgr -eq [IntPtr]::Zero) { Log 'FATAL: manager window never appeared'; exit 6 }
  Log ('manager window = ' + $mgr)
  [void][U32]::PostMessageW($mgr, $WM_COMMAND, [IntPtr]1401, [IntPtr]0)
  for ($i = 0; $i -lt 40; $i++) {
    $dlg = Find-One 'FluxPhraseSettingsDialog' $pid1
    if ($dlg -ne [IntPtr]::Zero) { break }
    Start-Sleep -Milliseconds 250
  }
  if ($dlg -eq [IntPtr]::Zero) { Log 'FATAL: settings dialog never appeared'; exit 5 }
  Log ('fallback route OK, settings dialog = ' + $dlg + ' (owner route, T1 stays unverified)')
}

# ---------------------------------------------------------------- step 5: About tab + check
$dpi = [U32]::GetDpiForWindow($dlg)
if ($dpi -le 0) { $dpi = 96 }
$s = $dpi / 96.0
Log ('dialog dpi = ' + $dpi + ' scale = ' + $s)
$tabX = [int][Math]::Round(116 * $s)
$tabY = [int][Math]::Round(23 * $s)
$updX = [int][Math]::Round(90 * $s)
$updY = [int][Math]::Round(284 * $s)

Click-At $dlg $tabX $tabY
Start-Sleep -Milliseconds 700
Log ('clicked the About tab at (' + $tabX + ',' + $tabY + ')')
Save-Shot $dlg (Join-Path $ShotDir '01-about-page.png') | Out-Null

Click-At $dlg $updX $updY
Log ('clicked check-for-updates at (' + $updX + ',' + $updY + ')')
Start-Sleep -Seconds 5
Save-Shot $dlg (Join-Path $ShotDir '02-after-check.png') | Out-Null

$tmpFile = Join-Path $env:TEMP 'FluxPhrase-update\FluxPhrase-1.4.0-setup.exe'
$got = $false
for ($i = 0; $i -lt 40; $i++) {
  if (Test-Path -LiteralPath $tmpFile) { $got = $true; break }
  Click-At $dlg $updX $updY
  if ($i -eq 3) { Save-Shot $dlg (Join-Path $ShotDir '03-update-available.png') | Out-Null }
  Start-Sleep -Seconds 2
}
if (-not $got) {
  Log 'T2 FAIL: the installer was never downloaded'
  Save-Shot $dlg (Join-Path $ShotDir '03-update-available.png') | Out-Null
  exit 3
}
$len = (Get-Item -LiteralPath $tmpFile).Length
$hash = (Get-FileHash -LiteralPath $tmpFile -Algorithm SHA256).Hash
Log ('T2 download OK: ' + $tmpFile + ' bytes=' + $len + ' sha256=' + $hash)
Save-Shot $dlg (Join-Path $ShotDir '04-downloading.png') | Out-Null

# ---------------------------------------------------------------- step 6: app exits, files replaced
Log 'waiting for the app to exit and the installer to replace the program files'
$deadline = (Get-Date).AddSeconds(180)
$newVersion = ''
while ((Get-Date) -lt $deadline) {
  if (-not (Get-Process -Id $pid1 -ErrorAction SilentlyContinue)) { Log 'app process exited (installer took over)' }
  $vv = (Get-Item -LiteralPath $Exe).VersionInfo.FileVersion
  if ($vv -like '1.4.0*') { $newVersion = $vv; break }
  Start-Sleep -Seconds 2
}
if ($newVersion -eq '') {
  Log ('T2 FAIL: installed version is still ' + (Get-Item -LiteralPath $Exe).VersionInfo.FileVersion)
  exit 2
}
Log ('T2 PASS: installed file version is now ' + $newVersion)

# ---------------------------------------------------------------- step 7: user data survived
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
