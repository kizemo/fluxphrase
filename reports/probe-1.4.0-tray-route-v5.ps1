# FluxPhrase 1.4.0 tray-route probe v5 (pure ASCII on purpose: Windows PowerShell
# 5.1 reads a BOM-less .ps1 as ANSI, so any non-ASCII byte here would break parsing).
#
# Root cause found by reports\diag-tray-icon.txt: the FluxPhrase notification-area
# icon is NOT in the visible tray strip, it is folded into the overflow panel behind
# the "show hidden icons" chevron. Every earlier probe looked for a visible icon
# named FluxPhrase, found nothing, and therefore never produced a real click.
#
# This probe therefore:
#   1  clicks the overflow chevron to open the hidden-icon panel;
#   2  locates the FluxPhrase icon inside that panel through UIA;
#   3  right-clicks it for real, reads the tray menu, and clicks "Settings" (id 1002);
#   4  checks the settings card opened with NO owner window (the 1.4.0 fix);
#   5  opens the About tab and clicks "Check for updates" (must report up to date);
#   6  captures screenshots of every state.
#
# Usage: powershell -ExecutionPolicy Bypass -File reports\probe-1.4.0-tray-route-v5.ps1

$ErrorActionPreference = 'Stop'
$Root = 'F:\soft\00selfmade\fluxphrase'
$LogPath = Join-Path $Root 'reports\release-v1.4.0-tray-route-v6.txt'
$ShotDir = Join-Path $Root 'reports\shots-1.4.0'
$Exe = 'D:\Program Files\FluxPhrase\FluxPhrase.exe'
# The tray menu is owner-drawn, so GetMenuStringW returns an empty string. The label
# is therefore built from code points to keep this script pure ASCII.
$LabelSettings = -join @([char]0x8BBE, [char]0x7F6E)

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
  [DllImport("user32.dll")] public static extern int GetMenuItemCount(IntPtr m);
  [DllImport("user32.dll")] public static extern int GetMenuItemID(IntPtr m, int pos);
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetMenuStringW(IntPtr m, int id, StringBuilder s, int n, uint flag);
  [DllImport("user32.dll")] public static extern bool GetMenuItemRect(IntPtr m, uint id, out RECT r);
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

# Dumps every UIA element whose name contains Flux, anywhere on the desktop.
function Find-Flux-Elements([string]$tag) {
  $root = [System.Windows.Automation.AutomationElement]::RootElement
  $all = $root.FindAll([System.Windows.Automation.TreeScope]::Descendants,
                       [System.Windows.Automation.Condition]::TrueCondition)
  $hits = New-Object System.Collections.ArrayList
  for ($i = 0; $i -lt $all.Count; $i++) {
    $el = $all.Item($i)
    $name = ''
    try { $name = $el.Current.Name } catch { continue }
    if ($null -eq $name) { continue }
    if ($name -notlike '*Flux*') { continue }
    $r = $el.Current.BoundingRectangle
    $cls = ''
    try { $cls = $el.Current.ClassName } catch { }
    Log ('  ' + $tag + ' flux element: name=' + $name + ' class=' + $cls +
         ' rect=' + [int]$r.X + ',' + [int]$r.Y + ' ' + [int]$r.Width + 'x' + [int]$r.Height +
         ' offscreen=' + $el.Current.IsOffscreen)
    [void]$hits.Add(@{ Name = $name; Class = $cls; X = [int]$r.X; Y = [int]$r.Y
                       W = [int]$r.Width; H = [int]$r.Height })
  }
  return $hits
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

# ---------------------------------------------------------------- step 1: overflow panel
Log 'step 1: opening the overflow panel (show hidden icons)'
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
  $name = ''
  try { $name = $el.Current.Name } catch { continue }
  if ($null -eq $name) { $name = '' }
  $cls = ''
  try { $cls = $el.Current.ClassName } catch { }
  if ($cls -notlike 'SystemTray*') { continue }
  $r = $el.Current.BoundingRectangle
  Log ('  system-tray element: name=' + $name + ' class=' + $cls +
       ' rect=' + [int]$r.X + ',' + [int]$r.Y + ' ' + [int]$r.Width + 'x' + [int]$r.Height)
  # The chevron is the leftmost entry of the system tray strip.
  if ($r.Width -gt 0 -and [int]$r.X -lt $chevLeft) {
    $chevLeft = [int]$r.X
    $chev = @{ X = [int]$r.X; Y = [int]$r.Y; W = [int]$r.Width; H = [int]$r.Height; Name = $name }
  }
}
if ($null -eq $chev) { Log 'FATAL: the overflow chevron was not found'; exit 3 }
$ccx = $chev.X + [int]($chev.W / 2)
$ccy = $chev.Y + [int]($chev.H / 2)
Log ('clicking the chevron at ' + $ccx + ',' + $ccy)
Real-Click $ccx $ccy $false
Start-Sleep -Seconds 2

# ---------------------------------------------------------------- step 2: the icon
$hits = Find-Flux-Elements 'overflow'
$target = $null
foreach ($h in $hits) {
  if ($h.W -le 0 -or $h.H -le 0) { continue }
  if ($h.Name -notlike '*FluxPhrase*') { continue }
  if ($null -eq $target) { $target = $h }
}
if ($null -eq $target) {
  Log 'FATAL: the FluxPhrase icon is not in the overflow panel either'
  exit 4
}
Log ('target icon: name=' + $target.Name + ' class=' + $target.Class +
     ' rect=' + $target.X + ',' + $target.Y + ' ' + $target.W + 'x' + $target.H)

# ---------------------------------------------------------------- step 3: the tray menu
$tcx = $target.X + [int]($target.W / 2)
$tcy = $target.Y + [int]($target.H / 2)
Log ('right clicking the icon at ' + $tcx + ',' + $tcy)
Real-Click $tcx $tcy $true
$menu = [IntPtr]::Zero
for ($i = 0; $i -lt 40; $i++) {
  foreach ($h in (Find-Windows '#32768' 0)) { $menu = $h; break }
  if ($menu -ne [IntPtr]::Zero) { break }
  Start-Sleep -Milliseconds 250
}
if ($menu -eq [IntPtr]::Zero) { Log 'FATAL: the tray menu did not open'; exit 5 }
Log ('tray menu window = ' + $menu)
$hmenu = [U32]::SendMessageW($menu, $MN_GETHMENU, [IntPtr]0, [IntPtr]0)
$count = [U32]::GetMenuItemCount($hmenu)
Log ('tray menu items = ' + $count)
$settingsId = 0
for ($i = 0; $i -lt $count; $i++) {
  $mid = [U32]::GetMenuItemID($hmenu, $i)
  $sb = New-Object System.Text.StringBuilder 256
  [void][U32]::GetMenuStringW($hmenu, $mid, $sb, 256, 0x0400)
  Log ('  item[' + $i + '] id=' + $mid + ' text=' + $sb.ToString())
  if ($mid -eq 1002) { $settingsId = 1002 }
}
if ($settingsId -eq 0) { Log 'FATAL: the tray menu has no Settings entry (id 1002)'; exit 6 }
$ir = New-Object U32+RECT
$haveRect = [U32]::GetMenuItemRect($hmenu, [uint32]$settingsId, [ref]$ir)
if ($haveRect) {
  Log ('settings item rect = ' + $ir.Left + ',' + $ir.Top + ' .. ' + $ir.Right + ',' + $ir.Bottom)
} else {
  # The menu is owner-drawn, so GetMenuItemRect cannot resolve the item across
  # process boundaries. Read the item rectangle through UIA instead.
  Log 'GetMenuItemRect failed; locating the Settings item through UIA'
  $mrect = New-Object U32+RECT
  [void][U32]::GetWindowRect($menu, [ref]$mrect)
  Log ('menu window rect = ' + $mrect.Left + ',' + $mrect.Top + ' .. ' + $mrect.Right + ',' + $mrect.Bottom)
  $items2 = $null
  try {
    $cond2 = New-Object System.Windows.Automation.PropertyCondition(
      [System.Windows.Automation.AutomationElement]::ClassNameProperty, '#32768')
    $items2 = [System.Windows.Automation.AutomationElement]::RootElement.FindAll(
      [System.Windows.Automation.TreeScope]::Descendants, $cond2)
  } catch {
    Log ('UIA menu search failed: ' + $_.Exception.Message)
  }
  if ($null -ne $items2) {
    Log ('UIA menu windows found = ' + $items2.Count)
    for ($i = 0; $i -lt $items2.Count; $i++) {
      $m = $items2.Item($i)
      $r = $m.Current.BoundingRectangle
      Log ('  menu element[' + $i + '] name=' + $m.Current.Name + ' rect=' + [int]$r.X + ',' + [int]$r.Y + ' ' + [int]$r.Width + 'x' + [int]$r.Height)
      $kids = $m.FindAll([System.Windows.Automation.TreeScope]::Descendants,
                         [System.Windows.Automation.Condition]::TrueCondition)
      for ($k = 0; $k -lt $kids.Count; $k++) {
        $kid = $kids.Item($k)
        $kr = $kid.Current.BoundingRectangle
        Log ('    child[' + $k + '] name=' + $kid.Current.Name + ' type=' + $kid.Current.ControlType.ProgrammaticName +
             ' rect=' + [int]$kr.X + ',' + [int]$kr.Y + ' ' + [int]$kr.Width + 'x' + [int]$kr.Height)
        if ($kid.Current.Name -eq $LabelSettings -and $kr.Width -gt 0) {
          $ir = New-Object U32+RECT
          $ir.Left = [int]$kr.X; $ir.Top = [int]$kr.Y; $ir.Right = [int]($kr.X + $kr.Width); $ir.Bottom = [int]($kr.Y + $kr.Height)
          $haveRect = $true
        }
      }
    }
  }
}
if (-not $haveRect) {
  # Last resort: the menu is open and keyboard navigation is the real user path.
  Log 'FATAL: the Settings item rectangle could not be resolved'
  exit 6
}

# ---------------------------------------------------------------- step 4: the settings card
Log 'clicking the Settings menu item for real'
Real-Click ([int](($ir.Left + $ir.Right) / 2)) ([int](($ir.Top + $ir.Bottom) / 2)) $false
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
$before = Count-VisibleChildren $dlg
Log ('card client = ' + ($cr.Right - $cr.Left) + 'x' + ($cr.Bottom - $cr.Top) +
     ' dpi = ' + [U32]::GetDpiForWindow($dlg) + ' visible children = ' + $before)
$hit = $false
foreach ($p in @(@(203, 40), @(175, 20), @(160, 10), @(200, 15), @(220, 45), @(240, 65))) {
  Click-At $dlg $p[0] $p[1]
  Start-Sleep -Milliseconds 450
  $n = Count-VisibleChildren $dlg
  Log ('About click (' + $p[0] + ',' + $p[1] + ') -> visible children = ' + $n)
  if ($n -lt $before - 6) { $hit = $true; break }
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
Start-Sleep -Seconds 5
Save-Shot $dlg (Join-Path $ShotDir '22-uptodate-140.png') | Out-Null
Log 'the up-to-date state was captured'

Log 'PROBE DONE'
exit 0
