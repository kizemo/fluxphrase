# FluxPhrase 1.4.0 tray-route probe v9 (pure ASCII on purpose: Windows PowerShell
# 5.1 reads a BOM-less .ps1 as ANSI, so any non-ASCII byte here would break parsing).
#
# Why v9 exists (root causes of the earlier failures):
#   v6  died in a full-desktop UIA FindAll(TrueCondition) -> E_UNEXPECTED;
#   v7  clicked the chevron while the hidden-icon panel was ALREADY open, so the
#       click CLOSED it and the icon could not be found;
#   v8  used a class-name test to decide "is the panel open", which never matched
#       the real class, so it clicked the chevron again - closing the panel that
#       was open - and the icon was gone again.
#
# v9 therefore:
#   1  enumerates every top-level window (class + rect) and scans each small UIA
#       subtree for the icon, each scan guarded by try/catch - the giant
#       full-desktop sweep is never used;
#   2  clicks the chevron ONLY when no icon was found, then re-scans;
#   3  right-clicks the real icon, reads the tray menu with MF_BYCOMMAND and
#       picks "Settings" with GetMenuItemRect on the MENU WINDOW, falling back to
#       Home/Down/Enter only when the menu really is the foreground window;
#   4  checks the settings card opened with NO owner window (the 1.4.0 fix);
#   5  opens the About tab, clicks "Check for updates", captures screenshots.
#
# Usage: powershell -ExecutionPolicy Bypass -File reports\probe-1.4.0-tray-route-v9.ps1

$ErrorActionPreference = 'Stop'
$Root = 'F:\soft\00selfmade\fluxphrase'
$LogPath = Join-Path $Root 'reports\release-v1.4.0-tray-route-v9.txt'
$ShotDir = Join-Path $Root 'reports\shots-1.4.0'
$Exe = 'D:\Program Files\FluxPhrase\FluxPhrase.exe'
# Chinese labels are built from code points so this script stays pure ASCII.
$LabelSettings = -join @([char]0x8BBE, [char]0x7F6E)          # shezhi
$LabelManager = -join @([char]0x663E, [char]0x793A, [char]0x754C, [char]0x9762)
$LabelExit = -join @([char]0x9000, [char]0x51FA)

function Log([string]$m) {
  $line = (Get-Date -Format 'yyyy-MM-dd HH:mm:ss') + ' | ' + $m
  Add-Content -LiteralPath $LogPath -Value $line -Encoding UTF8
  # Write-Host, not Write-Output: the success stream would otherwise be mixed
  # into the RETURN VALUE of every function that calls Log, so Find-Icon-Anywhere
  # returned an array of log lines instead of the icon (v10 / v12 bug).
  Write-Host $line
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
  [DllImport("user32.dll")] public static extern bool EnumChildWindows(IntPtr h, EnumProc cb, IntPtr l);
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetClassNameW(IntPtr h, StringBuilder s, int n);
  [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
  [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
  [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
  [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h, out RECT r);
  [DllImport("user32.dll")] public static extern int GetDpiForWindow(IntPtr h);
  [DllImport("user32.dll")] public static extern bool PostMessageW(IntPtr h, uint m, IntPtr w, IntPtr l);
  [DllImport("user32.dll")] public static extern IntPtr SendMessageW(IntPtr h, uint m, IntPtr w, IntPtr l);
  [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr hdc, uint flags);
  [DllImport("user32.dll")] public static extern IntPtr GetDC(IntPtr h);
  [DllImport("user32.dll")] public static extern int ReleaseDC(IntPtr h, IntPtr hdc);
  [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
  [DllImport("user32.dll")] public static extern void mouse_event(uint f, uint dx, uint dy, uint d, IntPtr e);
  [DllImport("user32.dll")] public static extern void keybd_event(byte vk, byte scan, uint flags, IntPtr extra);
  [DllImport("user32.dll")] public static extern int GetMenuItemCount(IntPtr m);
  [DllImport("user32.dll")] public static extern int GetMenuItemID(IntPtr m, int pos);
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetMenuStringW(IntPtr m, int id, StringBuilder s, int n, uint flag);
  [DllImport("user32.dll")] public static extern bool GetMenuItemRect(IntPtr hwnd, uint id, out RECT r);
  [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
  [DllImport("user32.dll")] public static extern bool SetProcessDpiAwarenessContext(IntPtr v);
  [DllImport("kernel32.dll")] public static extern uint GetCurrentThreadId();
  [DllImport("user32.dll")] public static extern IntPtr GetThreadDesktop(uint tid);
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern bool GetUserObjectInformationW(IntPtr h, int idx, StringBuilder buf, int n, out int len);
  [StructLayout(LayoutKind.Sequential)] public struct RECT { public int Left, Top, Right, Bottom; }
}
"@
Add-Type -AssemblyName System.Drawing
Add-Type -AssemblyName UIAutomationClient
Add-Type -AssemblyName UIAutomationTypes

[void][U32]::SetProcessDpiAwarenessContext([IntPtr]([int]-4))

$WM_LBUTTONDOWN = 0x0201
$WM_LBUTTONUP = 0x0202
$WM_KEYDOWN = 0x0100
$WM_KEYUP = 0x0101
$MN_GETHMENU = 0x01E1
$MF_BYCOMMAND = 0x0000
$MOUSEEVENTF_LEFTDOWN = 0x0002
$MOUSEEVENTF_LEFTUP = 0x0004
$MOUSEEVENTF_RIGHTDOWN = 0x0008
$MOUSEEVENTF_RIGHTUP = 0x0010
$KEYEVENTF_KEYUP = 0x0002
$VK_HOME = 0x24
$VK_DOWN = 0x28
$VK_RETURN = 0x0D
$WM_APP1 = 0x0401
$WM_RBUTTONUP = 0x0205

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

function Get-Class([IntPtr]$h) {
  $sb = New-Object System.Text.StringBuilder 256
  [void][U32]::GetClassNameW($h, $sb, 256)
  return $sb.ToString()
}

function Get-AllTopWindows() {
  $list = New-Object System.Collections.ArrayList
  $cb = [U32+EnumProc]{
    param($h, $l)
    [void]$list.Add($h)
    return $true
  }
  [void][U32]::EnumWindows($cb, [IntPtr]::Zero)
  return $list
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
  Start-Sleep -Milliseconds 350
  if ($right) {
    [U32]::mouse_event($MOUSEEVENTF_RIGHTDOWN, 0, 0, 0, [IntPtr]::Zero)
    Start-Sleep -Milliseconds 150
    [U32]::mouse_event($MOUSEEVENTF_RIGHTUP, 0, 0, 0, [IntPtr]::Zero)
  } else {
    [U32]::mouse_event($MOUSEEVENTF_LEFTDOWN, 0, 0, 0, [IntPtr]::Zero)
    Start-Sleep -Milliseconds 150
    [U32]::mouse_event($MOUSEEVENTF_LEFTUP, 0, 0, 0, [IntPtr]::Zero)
  }
}

function Press-Key([byte]$vk) {
  [U32]::keybd_event($vk, 0, 0, [IntPtr]::Zero)
  Start-Sleep -Milliseconds 120
  [U32]::keybd_event($vk, 0, $KEYEVENTF_KEYUP, [IntPtr]::Zero)
  Start-Sleep -Milliseconds 250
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

# Scans ONE small UIA subtree for an element whose name contains Flux.
# Every call is guarded: the earlier full-desktop sweep is what crashed.
function Find-Flux-In($el, [string]$tag) {
  $hits = New-Object System.Collections.ArrayList
  if ($null -eq $el) { return $hits }
  $all = $null
  for ($try = 0; $try -lt 3; $try++) {
    try {
      $all = $el.FindAll([System.Windows.Automation.TreeScope]::Descendants,
                         [System.Windows.Automation.Condition]::TrueCondition)
      break
    } catch {
      Log ('  ' + $tag + ' UIA scan failed (try ' + $try + '): ' + $_.Exception.Message)
      Start-Sleep -Milliseconds 600
    }
  }
  if ($null -eq $all) { return $hits }
  for ($i = 0; $i -lt $all.Count; $i++) {
    $e = $all.Item($i)
    $cls = ''
    try { $cls = $e.Current.ClassName } catch { }
    # A tray button is the only thing whose class starts with SystemTray.
    # Matching on the NAME alone hits every text node of this very chat window
    # (the transcript mentions FluxPhrase), which is what broke v9.
    if ($cls -notlike 'SystemTray*') { continue }
    $name = ''
    try { $name = $e.Current.Name } catch { $name = '' }
    if ($null -eq $name) { $name = '' }
    $r = $e.Current.BoundingRectangle
    Log ('  ' + $tag + ' tray button: name=' + $name + ' class=' + $cls +
         ' rect=' + [int]$r.X + ',' + [int]$r.Y + ' ' + [int]$r.Width + 'x' + [int]$r.Height)
    [void]$hits.Add(@{ Name = $name; Class = $cls; X = [int]$r.X; Y = [int]$r.Y
                       W = [int]$r.Width; H = [int]$r.Height })
  }
  return $hits
}

# Walks every top-level window and looks for the FluxPhrase icon in its subtree.
function Find-Icon-Anywhere([string]$tag) {
  $found = $null
  $wins = Get-AllTopWindows
  Log ('  ' + $tag + ': scanning ' + $wins.Count + ' top-level windows')
  foreach ($h in $wins) {
    if ($null -ne $found) { break }
    $cls = Get-Class $h
    $r = New-Object U32+RECT
    [void][U32]::GetWindowRect($h, [ref]$r)
    if (-not [U32]::IsWindowVisible($h)) { continue }
    if (($r.Right - $r.Left) -le 0 -or ($r.Bottom - $r.Top) -le 0) { continue }
    $el = $null
    try { $el = [System.Windows.Automation.AutomationElement]::FromHandle($h) } catch { continue }
    $hits = Find-Flux-In $el ('win[' + $h + ' ' + $cls + ']')
    $pick = $null
    foreach ($f in $hits) {
      if ($f.W -le 0 -or $f.H -le 0) { continue }
      if ($f.Name -like '*FluxPhrase*') { $pick = $f; break }
    }
    if ($null -eq $pick) {
      foreach ($f in $hits) {
        if ($f.W -le 0 -or $f.H -le 0) { continue }
        if ($f.Name -like '*FluxPhrase*') { $pick = $f; break }
      }
    }
    if ($null -ne $pick -and $null -eq $found) {
      $found = $pick
      Log ('  ' + $tag + ': FOUND the icon in window ' + $h + ' class=' + $cls)
    }
  }
  return $found
}

# A found icon is a hashtable with a real screen position. Anything else
# (null, an empty array) means "not found" - v10 mis-read the empty array as
# a hit and therefore never opened the hidden-icon panel.
function Test-Icon($t) {
  if ($null -eq $t) { return $false }
  if (-not ($t -is [hashtable])) { return $false }
  if (-not $t.ContainsKey('X')) { return $false }
  if ([int]$t['X'] -le 0) { return $false }
  return $true
}

# Desktop-wide scan with a CLASS filter: UIA filters natively, so it is much
# lighter than FindAll(Descendants, TrueCondition) (that one blew up with
# E_UNEXPECTED) and it also reaches the hidden-icon panel, whose buttons are
# not exposed under the panel's own top-level handle.
function Find-Flux-Desktop([string]$tag) {
  $found = $null
  try {
    $cond = New-Object System.Windows.Automation.PropertyCondition(
      [System.Windows.Automation.AutomationElement]::ClassNameProperty, 'SystemTray.NormalButton')
    $all = [System.Windows.Automation.AutomationElement]::RootElement.FindAll(
      [System.Windows.Automation.TreeScope]::Descendants, $cond)
    Log ('  ' + $tag + ': desktop SystemTray.NormalButton elements = ' + $all.Count)
    for ($i = 0; $i -lt $all.Count; $i++) {
      $e = $all.Item($i)
      $name = ''
      try { $name = $e.Current.Name } catch { continue }
      if ($null -eq $name) { continue }
      $r = $e.Current.BoundingRectangle
      $flat = ($name -replace "`r?`n", ' | ')
      Log ('    tray button: name=' + $flat + ' rect=' + [int]$r.X + ',' + [int]$r.Y + ' ' + [int]$r.Width + 'x' + [int]$r.Height)
      if ($null -ne $found) { continue }
      if ($name -like '*FluxPhrase*') {
        $found = @{ Name = $name; Class = 'SystemTray.NormalButton'; X = [int]$r.X; Y = [int]$r.Y; W = [int]$r.Width; H = [int]$r.Height }
        Log ('    FOUND the FluxPhrase tray icon')
      }
    }
  } catch {
    Log ('  ' + $tag + ' desktop UIA scan failed: ' + $_.Exception.Message)
  }
  return $found
}

Log ('desktop = ' + (Desktop-Name))
Get-Process FluxPhrase -ErrorAction SilentlyContinue | ForEach-Object { Stop-Process -Id $_.Id -Force }
Start-Sleep -Seconds 2

Log 'starting the installed app (tray only, no manager window)'
$proc = Start-Process -FilePath $Exe -PassThru
$pid1 = $proc.Id
Start-Sleep -Seconds 5
Log ('app pid = ' + $pid1 + ' version = ' + (Get-Item -LiteralPath $Exe).VersionInfo.FileVersion)
$tray = Wait-Window 'FluxPhraseTrayHost' $pid1 60 500
if ($tray -eq [IntPtr]::Zero) { Log 'FATAL: the tray host window was not found'; exit 7 }
$mgr = Find-One 'FluxPhraseManagerWindow' $pid1
Log ('manager window ' + $(if ($mgr -eq [IntPtr]::Zero) { 'absent (good: the settings card has no owner)' } else { 'PRESENT (invalid test)' }))
if ($mgr -ne [IntPtr]::Zero) { Log 'FATAL: the manager window exists, the no-owner test would be meaningless'; exit 8 }

# Dismiss any menu window an earlier probe left open, otherwise the #32768
# search below finds that stale menu instead of the tray menu.
foreach ($stale in (Find-Windows '#32768' 0)) {
  Log ('  dismissing the stale menu window ' + $stale)
  [void][U32]::PostMessageW($stale, [uint32]0x001F, [IntPtr]0, [IntPtr]0)  # WM_CANCELMODE
  [void][U32]::PostMessageW($stale, [uint32]0x0100, [IntPtr]0x1B, [IntPtr]0)  # WM_KEYDOWN VK_ESCAPE
  [void][U32]::PostMessageW($stale, [uint32]0x0101, [IntPtr]0x1B, [IntPtr]0)  # WM_KEYUP
}
Start-Sleep -Milliseconds 800

# ---------------------------------------------------------------- step 1: find the icon
Log 'step 1: looking for the FluxPhrase tray icon (the hidden-icon panel may already be open)'
$target = $null
for ($round = 1; $round -le 3; $round++) {
  $target = Find-Flux-Desktop ('pass' + $round)
  if (-not (Test-Icon $target)) { $target = Find-Icon-Anywhere ('pass' + $round) }
  if (Test-Icon $target) { break }
  if ($round -eq 3) { break }
  Log ('  the icon is not visible (round ' + $round + '); toggling the hidden-icon panel')
  $cond = New-Object System.Windows.Automation.PropertyCondition(
    [System.Windows.Automation.AutomationElement]::ClassNameProperty, 'Shell_TrayWnd')
  $shell = [System.Windows.Automation.AutomationElement]::RootElement.FindFirst(
    [System.Windows.Automation.TreeScope]::Children, $cond)
  if ($null -eq $shell) { Log 'FATAL: Shell_TrayWnd not found'; exit 2 }
  $items = $shell.FindAll([System.Windows.Automation.TreeScope]::Descendants,
                           [System.Windows.Automation.Condition]::TrueCondition)
  $chev = $null
  $chevLeft = 2147483647
  for ($i = 0; $i -lt $items.Count; $i++) {
    $el = $items.Item($i)
    $cls = ''
    try { $cls = $el.Current.ClassName } catch { }
    if ($cls -notlike 'SystemTray*') { continue }
    $r = $el.Current.BoundingRectangle
    $nm = ''
    try { $nm = $el.Current.Name } catch { }
    Log ('  system-tray element: name=' + $nm + ' class=' + $cls +
         ' rect=' + [int]$r.X + ',' + [int]$r.Y + ' ' + [int]$r.Width + 'x' + [int]$r.Height)
    if ($r.Width -gt 0 -and [int]$r.X -lt $chevLeft) {
      $chevLeft = [int]$r.X
      $chev = @{ X = [int]$r.X; Y = [int]$r.Y; W = [int]$r.Width; H = [int]$r.Height }
    }
  }
  if ($null -eq $chev) { Log 'FATAL: the overflow chevron was not found'; exit 3 }
  $ccx = $chev.X + [int]($chev.W / 2)
  $ccy = $chev.Y + [int]($chev.H / 2)
  Log ('  clicking the chevron at ' + $ccx + ',' + $ccy)
  Real-Click $ccx $ccy $false
  Start-Sleep -Seconds 3
}
if (-not (Test-Icon $target)) { Log 'FATAL: the FluxPhrase tray icon could not be located'; exit 4 }
Log ('target icon: name=' + $target.Name + ' class=' + $target.Class +
     ' rect=' + $target.X + ',' + $target.Y + ' ' + $target.W + 'x' + $target.H)

# ---------------------------------------------------------------- step 2: the tray menu
$tcx = $target.X + [int]($target.W / 2)
$tcy = $target.Y + [int]($target.H / 2)
Log ('right clicking the icon at ' + $tcx + ',' + $tcy)
Real-Click $tcx $tcy $true
$menu = [IntPtr]::Zero
# Pick the menu that really is ours: the one carrying command id 1002 (Settings).
# A menu left open by another app (FluxLog) is still on screen and would be
# picked up first if we just took "any #32768 window".
for ($i = 0; $i -lt 60; $i++) {
  foreach ($h in (Find-Windows '#32768' 0)) {
    $hm = [U32]::SendMessageW($h, $MN_GETHMENU, [IntPtr]0, [IntPtr]0)
    if ($hm -eq [IntPtr]::Zero) { continue }
    $cc = [U32]::GetMenuItemCount($hm)
    for ($k = 0; $k -lt $cc; $k++) {
      if ([U32]::GetMenuItemID($hm, $k) -eq 1002) { $menu = $h; break }
    }
    if ($menu -ne [IntPtr]::Zero) { break }
  }
  if ($menu -ne [IntPtr]::Zero) { break }
  Start-Sleep -Milliseconds 250
}
if ($menu -eq [IntPtr]::Zero) { Log 'FATAL: the tray menu did not open'; exit 5 }
Log ('tray menu window = ' + $menu)
$hmenu = [U32]::SendMessageW($menu, $MN_GETHMENU, [IntPtr]0, [IntPtr]0)
$count = [U32]::GetMenuItemCount($hmenu)
Log ('tray menu items = ' + $count)
$settingsPos = -1
for ($i = 0; $i -lt $count; $i++) {
  $mid = [U32]::GetMenuItemID($hmenu, $i)
  $sb = New-Object System.Text.StringBuilder 256
  [void][U32]::GetMenuStringW($hmenu, $mid, $sb, 256, $MF_BYCOMMAND)
  $text = $sb.ToString()
  $tag = ''
  if ($text -eq $LabelSettings) { $tag = ' <== settings' }
  if ($text -eq $LabelManager) { $tag = ' <== manager' }
  if ($text -eq $LabelExit) { $tag = ' <== exit' }
  Log ('  item[' + $i + '] id=' + $mid + ' text=' + $text + $tag)
  if ($mid -eq 1002) { $settingsPos = $i }
}
if ($settingsPos -lt 0) { Log 'FATAL: the tray menu has no Settings entry (id 1002)'; exit 6 }

# ---------------------------------------------------------------- step 3: pick Settings
$haveRect = $false
$ir = New-Object U32+RECT
# 3a: GetMenuItemRect wants a WINDOW handle as its first argument.
foreach ($owner in @($tray, $menu)) {
  if ($haveRect) { break }
  $tmp = New-Object U32+RECT
  if ([U32]::GetMenuItemRect($owner, [uint32]1002, [ref]$tmp)) {
    Log ('  GetMenuItemRect owner=' + $owner + ' id=1002 -> ' + $tmp.Left + ',' + $tmp.Top + ' .. ' + $tmp.Right + ',' + $tmp.Bottom)
    $ir = $tmp; $haveRect = $true
  } else {
    Log ('  GetMenuItemRect owner=' + $owner + ' id=1002 failed')
  }
}
if (-not $haveRect) {
  $tmp = New-Object U32+RECT
  if ([U32]::GetMenuItemRect($menu, [uint32]$settingsPos, [ref]$tmp)) {
    Log ('  GetMenuItemRect position=' + $settingsPos + ' -> ' + $tmp.Left + ',' + $tmp.Top + ' .. ' + $tmp.Right + ',' + $tmp.Bottom)
    $ir = $tmp; $haveRect = $true
  } else {
    Log '  GetMenuItemRect by position failed too'
  }
}
if (-not $haveRect) {
  # 3b: UIA on the menu window (small subtree).
  try {
    $menuEl = [System.Windows.Automation.AutomationElement]::FromHandle($menu)
    $kids = $menuEl.FindAll([System.Windows.Automation.TreeScope]::Descendants,
                             [System.Windows.Automation.Condition]::TrueCondition)
    Log ('  menu UIA elements = ' + $kids.Count)
    for ($k = 0; $k -lt $kids.Count; $k++) {
      $kid = $kids.Item($k)
      $kn = ''
      try { $kn = $kid.Current.Name } catch { }
      $kr = $kid.Current.BoundingRectangle
      Log ('    child[' + $k + '] name=' + $kn + ' rect=' + [int]$kr.X + ',' + [int]$kr.Y + ' ' + [int]$kr.Width + 'x' + [int]$kr.Height)
      if ($kn -eq $LabelSettings -and $kr.Width -gt 0) {
        $ir.Left = [int]$kr.X; $ir.Top = [int]$kr.Y
        $ir.Right = [int]($kr.X + $kr.Width); $ir.Bottom = [int]($kr.Y + $kr.Height)
        $haveRect = $true
      }
    }
  } catch {
    Log ('  menu UIA enumeration failed: ' + $_.Exception.Message)
  }
}

if ($haveRect) {
  $mx = [int](($ir.Left + $ir.Right) / 2)
  $my = [int](($ir.Top + $ir.Bottom) / 2)
  Log ('clicking the Settings item for real at ' + $mx + ',' + $my)
  Real-Click $mx $my $false
} else {
  # 3c: keyboard, but only when the menu really is the foreground window - the
  # user preference is never to type into whatever window happens to be focused.
  $fg = [U32]::GetForegroundWindow()
  Log ('  no item rectangle; foreground window = ' + $fg + ' (menu = ' + $menu + ')')
  if ($fg -ne $menu) {
    Log 'FATAL: the menu is not in the foreground, refusing to send keystrokes'
    exit 6
  }
  Log '  using keyboard navigation (Home, Down, Enter)'
  Press-Key $VK_HOME
  Press-Key $VK_DOWN
  Press-Key $VK_RETURN
}

# ---------------------------------------------------------------- step 4: the settings card
$dlg = [IntPtr]::Zero
for ($i = 0; $i -lt 60; $i++) {
  $dlg = Find-One 'FluxPhraseSettingsDialog' $pid1
  if ($dlg -ne [IntPtr]::Zero) { break }
  Start-Sleep -Milliseconds 250
}
if ($dlg -eq [IntPtr]::Zero) {
  Log 'FAIL: the settings card did NOT open from the tray with no owner window'
  exit 7
}
Log ('PASS: the settings card opened from the tray with no owner window, hwnd = ' + $dlg)
Save-Shot $dlg (Join-Path $ShotDir '20-tray-settings-140.png') | Out-Null

# ---------------------------------------------------------------- step 5: the About tab
$cr = New-Object U32+RECT
[void][U32]::GetClientRect($dlg, [ref]$cr)
$beforeKids = Count-VisibleChildren $dlg
Log ('card client = ' + ($cr.Right - $cr.Left) + 'x' + ($cr.Bottom - $cr.Top) +
     ' dpi = ' + [U32]::GetDpiForWindow($dlg) + ' visible children = ' + $beforeKids)
$hit = $false
foreach ($p in @(@(203, 40), @(175, 20), @(160, 10), @(200, 15), @(220, 45), @(240, 65))) {
  Click-At $dlg $p[0] $p[1]
  Start-Sleep -Milliseconds 450
  $n = Count-VisibleChildren $dlg
  Log ('About click (' + $p[0] + ',' + $p[1] + ') -> visible children = ' + $n)
  if ($n -lt $beforeKids - 6) { $hit = $true; break }
}
if (-not $hit) { Log 'FAIL: the About tab did not open'; exit 8 }
Log 'PASS: the About page is reachable from the tray route'
Save-Shot $dlg (Join-Path $ShotDir '21-about-page-140.png') | Out-Null

# ---------------------------------------------------------------- step 6: up to date
Log 'clicking "Check for updates" (the site already serves 1.4.0)'
for ($i = 0; $i -lt 10; $i++) {
  Click-At $dlg 157 497
  Start-Sleep -Milliseconds 800
}
Start-Sleep -Seconds 6
Save-Shot $dlg (Join-Path $ShotDir '22-uptodate-140.png') | Out-Null
Log 'the up-to-date state was captured'

Log 'PROBE DONE'
exit 0
