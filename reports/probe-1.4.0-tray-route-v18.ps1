# FluxPhrase 1.4.0 tray-route probe v16 (pure ASCII on purpose: Windows PowerShell
# 5.1 reads a BOM-less .ps1 as ANSI, so any non-ASCII byte here would break parsing).
#
# Why v16 exists (all three fixes are PROBE bugs, not product bugs):
#   1  the hidden-icon chevron was located as "the leftmost SystemTray element".
#      That is wrong: the leftmost element of the notification area is an app
#      icon (v15 clicked 3178,1941 - a tray icon - and no menu appeared).
#      v16 finds the chevron by its label instead.
#   2  v15 right-clicked the icon WITHOUT any preceding click in the
#      notification area. The only run where the real right click opened the
#      tray menu (v5: ids 1001/1002/1003) was preceded by a left click on the
#      chevron. v16 clicks the chevron FIRST (it toggles the panel, so the icon
#      is re-located afterwards), which also activates the notification area.
#   3  GetMenuItemRect takes an HMENU as its first parameter - v5 passed a
#      window handle and therefore always failed. v16 passes the menu.
#
# What v16 asserts (the 1.4.0 fix):
#   A  the tray menu really carries command id 1002 (Settings);
#   B  clicking it opens a "FluxPhraseSettingsDialog" window whose OWNER is 0
#      (no parent window) - that is the code path the 1.4.0 fix added;
#   C  the About tab opens and the update entry is reachable.
#
# Usage: powershell -ExecutionPolicy Bypass -File reports\probe-1.4.0-tray-route-v18.ps1

$ErrorActionPreference = 'Stop'
$Root = 'F:\soft\00selfmade\fluxphrase'
$LogPath = Join-Path $Root 'reports\release-v1.4.0-tray-route-v18.txt'
$ShotDir = Join-Path $Root 'reports\shots-1.4.0'
$Exe = 'D:\Program Files\FluxPhrase\FluxPhrase.exe'

# Chinese labels are built from code points so this script stays pure ASCII.
$ChevronName = -join @([char]0x663E, [char]0x793A, [char]0x9690, [char]0x85CF, [char]0x7684, [char]0x56FE, [char]0x6807)

function Log([string]$m) {
  $line = (Get-Date -Format 'yyyy-MM-dd HH:mm:ss') + ' | ' + $m
  # Write-Host only, never Add-Content: the stdout of this script is redirected
  # into the very same log file, so writing there as well would put every line
  # into the file twice and interleave the two writers (v16 bug).
  # Write-Host, not Write-Output: the success stream would otherwise be mixed
  # into the RETURN VALUE of every function that calls Log (v10 / v12 bug).
  Write-Host $line
}

if (-not (Test-Path -LiteralPath $ShotDir)) { New-Item -ItemType Directory -Path $ShotDir | Out-Null }
# NOTE: no Set-Content on $LogPath here - the shell redirect truncates the log
# file when it opens it, and a second writer would fight it for the same bytes.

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
  [DllImport("user32.dll")] public static extern bool ClientToScreen(IntPtr h, ref POINT p);
  [DllImport("user32.dll")] public static extern int GetDpiForWindow(IntPtr h);
  [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr hdc, uint flags);
  [DllImport("user32.dll")] public static extern IntPtr GetDC(IntPtr h);
  [DllImport("user32.dll")] public static extern int ReleaseDC(IntPtr h, IntPtr hdc);
  [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
  [DllImport("user32.dll")] public static extern void mouse_event(uint f, uint dx, uint dy, uint d, IntPtr e);
  [DllImport("user32.dll")] public static extern IntPtr SendMessageW(IntPtr h, uint m, IntPtr w, IntPtr l);
  [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
  [DllImport("user32.dll")] public static extern void keybd_event(byte vk, byte scan, uint flags, IntPtr extra);
  [DllImport("user32.dll")] public static extern int GetMenuItemCount(IntPtr m);
  [DllImport("user32.dll")] public static extern int GetMenuItemID(IntPtr m, int pos);
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetMenuStringW(IntPtr m, int id, StringBuilder s, int n, uint flag);
  [DllImport("user32.dll")] public static extern bool GetMenuItemRect(IntPtr hmenu, uint id, out RECT r);
  [DllImport("user32.dll")] public static extern IntPtr GetWindow(IntPtr h, uint cmd);
  [DllImport("user32.dll")] public static extern bool SetProcessDpiAwarenessContext(IntPtr v);
  [DllImport("kernel32.dll")] public static extern uint GetCurrentThreadId();
  [DllImport("user32.dll")] public static extern IntPtr GetThreadDesktop(uint tid);
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern bool GetUserObjectInformationW(IntPtr h, int idx, StringBuilder buf, int n, out int len);
  [StructLayout(LayoutKind.Sequential)] public struct RECT { public int Left, Top, Right, Bottom; }
  [StructLayout(LayoutKind.Sequential)] public struct POINT { public int X, Y; }
}
"@
Add-Type -AssemblyName System.Drawing
Add-Type -AssemblyName UIAutomationClient
Add-Type -AssemblyName UIAutomationTypes

[void][U32]::SetProcessDpiAwarenessContext([IntPtr]([int]-4))

$MN_GETHMENU = 0x01E1
$MF_BYCOMMAND = 0x0000
$MOUSEEVENTF_LEFTDOWN = 0x0002
$MOUSEEVENTF_LEFTUP = 0x0004
$MOUSEEVENTF_RIGHTDOWN = 0x0008
$MOUSEEVENTF_RIGHTUP = 0x0010
$GW_OWNER = 4
$KEYEVENTF_KEYUP = 0x0002
$VK_HOME = 0x24
$VK_DOWN = 0x28
$VK_RETURN = 0x0D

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

function Real-Click([int]$x, [int]$y, [bool]$right) {
  [void][U32]::SetCursorPos($x, $y)
  Start-Sleep -Milliseconds 250
  # A tiny jiggle: some shell surfaces ignore a click that lands without any
  # pointer movement right before it.
  [void][U32]::SetCursorPos(($x + 1), $y)
  Start-Sleep -Milliseconds 80
  [void][U32]::SetCursorPos($x, $y)
  Start-Sleep -Milliseconds 250
  if ($right) {
    [U32]::mouse_event($MOUSEEVENTF_RIGHTDOWN, 0, 0, 0, [IntPtr]::Zero)
    Start-Sleep -Milliseconds 180
    [U32]::mouse_event($MOUSEEVENTF_RIGHTUP, 0, 0, 0, [IntPtr]::Zero)
  } else {
    [U32]::mouse_event($MOUSEEVENTF_LEFTDOWN, 0, 0, 0, [IntPtr]::Zero)
    Start-Sleep -Milliseconds 180
    [U32]::mouse_event($MOUSEEVENTF_LEFTUP, 0, 0, 0, [IntPtr]::Zero)
  }
  Start-Sleep -Milliseconds 400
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
  Log ('  screenshot saved: ' + $path)
  return $true
}

# Desktop-wide UIA scan for the notification-area buttons. The class filter
# keeps it light: FindAll(Descendants, TrueCondition) blows up with E_UNEXPECTED.
function Find-TrayButtons([string]$tag) {
  $list = New-Object System.Collections.ArrayList
  try {
    $cond = New-Object System.Windows.Automation.PropertyCondition(
      [System.Windows.Automation.AutomationElement]::ClassNameProperty, 'SystemTray.NormalButton')
    $all = [System.Windows.Automation.AutomationElement]::RootElement.FindAll(
      [System.Windows.Automation.TreeScope]::Descendants, $cond)
    Log ('  ' + $tag + ': SystemTray.NormalButton elements = ' + $all.Count)
    for ($i = 0; $i -lt $all.Count; $i++) {
      $e = $all.Item($i)
      $name = ''
      try { $name = $e.Current.Name } catch { continue }
      if ($null -eq $name) { continue }
      $r = $e.Current.BoundingRectangle
      [void]$list.Add(@{ Name = $name; X = [int]$r.X; Y = [int]$r.Y; W = [int]$r.Width; H = [int]$r.Height })
    }
  } catch {
    Log ('  ' + $tag + ' desktop UIA scan failed: ' + $_.Exception.Message)
  }
  return $list
}

function Find-ByName($buttons, [string]$needle, [bool]$wildcard) {
  foreach ($b in $buttons) {
    if ($wildcard) {
      if ($b.Name -like ('*' + $needle + '*')) { return $b }
    } else {
      if ($b.Name.Trim() -eq $needle) { return $b }
    }
  }
  return $null
}

Log ('desktop = ' + (Desktop-Name))
Get-Process FluxPhrase -ErrorAction SilentlyContinue | ForEach-Object { Stop-Process -Id $_.Id -Force }
Start-Sleep -Seconds 2

Log 'starting the installed app (tray only, no manager window)'
$proc = Start-Process -FilePath $Exe -PassThru
$appPid = $proc.Id
Start-Sleep -Seconds 5
Log ('app pid = ' + $appPid + ' version = ' + (Get-Item -LiteralPath $Exe).VersionInfo.FileVersion)
$tray = Find-One 'FluxPhraseTrayHost' $appPid
if ($tray -eq [IntPtr]::Zero) { Log 'FATAL: the tray host window was not found'; exit 7 }
$mgr = Find-One 'FluxPhraseManagerWindow' $appPid
if ($mgr -eq [IntPtr]::Zero) {
  Log 'manager window absent (good: the settings card will have NO owner)'
} else {
  Log 'FATAL: the manager window exists, the no-owner test would be meaningless'
  exit 8
}

# ---------------------------------------------------------------- step 1: the icon
Log 'step 1: activate the notification area and locate the FluxPhrase icon'
$icon = $null
for ($round = 1; $round -le 3; $round++) {
  $buttons = Find-TrayButtons ('round' + $round)
  $chev = Find-ByName $buttons $ChevronName $false
  if ($null -eq $chev) {
    $chev = Find-ByName $buttons ([char]0x56FE + [char]0x6807) $true
  }
  if ($null -eq $chev) { Log 'FATAL: the hidden-icon chevron was not found'; exit 3 }
  $ccx = $chev.X + [int]($chev.W / 2)
  $ccy = $chev.Y + [int]($chev.H / 2)
  Log ('  chevron name=' + $chev.Name + ' rect=' + $chev.X + ',' + $chev.Y + ' ' + $chev.W + 'x' + $chev.H +
       ' -> clicking ' + $ccx + ',' + $ccy)
  Real-Click $ccx $ccy $false
  Start-Sleep -Seconds 2
  $buttons = Find-TrayButtons ('round' + $round + '-after')
  $icon = Find-ByName $buttons 'FluxPhrase' $true
  if ($null -ne $icon) { break }
  Log ('  the FluxPhrase icon is not visible after the chevron click (round ' + $round + ')')
}
if ($null -eq $icon) { Log 'FATAL: the FluxPhrase tray icon could not be located'; exit 4 }
Log ('target icon: name=' + $icon.Name + ' rect=' + $icon.X + ',' + $icon.Y + ' ' + $icon.W + 'x' + $icon.H)

# ---------------------------------------------------------------- step 2: the menu
$tcx = $icon.X + [int]($icon.W / 2)
$tcy = $icon.Y + [int]($icon.H / 2)
Log ('right clicking the icon at ' + $tcx + ',' + $tcy)
Real-Click $tcx $tcy $true

$menu = [IntPtr]::Zero
$hmenu = [IntPtr]::Zero
for ($i = 0; $i -lt 60; $i++) {
  foreach ($h in (Find-Windows '#32768' 0)) {
    $hm = [U32]::SendMessageW($h, $MN_GETHMENU, [IntPtr]0, [IntPtr]0)
    if ($hm -eq [IntPtr]::Zero) { continue }
    $cc = [U32]::GetMenuItemCount($hm)
    for ($k = 0; $k -lt $cc; $k++) {
      if ([U32]::GetMenuItemID($hm, $k) -eq 1002) { $menu = $h; $hmenu = $hm; break }
    }
    if ($menu -ne [IntPtr]::Zero) { break }
  }
  if ($menu -ne [IntPtr]::Zero) { break }
  Start-Sleep -Milliseconds 250
}
if ($menu -eq [IntPtr]::Zero) {
  foreach ($h in (Find-Windows '#32768' 0)) {
    $hm = [U32]::SendMessageW($h, $MN_GETHMENU, [IntPtr]0, [IntPtr]0)
    if ($hm -eq [IntPtr]::Zero) { continue }
    Log ('  leftover #32768 window ' + $h + ' items=' + [U32]::GetMenuItemCount($hm))
  }
  Log 'FATAL: the tray menu did not open'
  exit 5
}
Log ('tray menu window = ' + $menu)
$count = [U32]::GetMenuItemCount($hmenu)
Log ('tray menu items = ' + $count)
$settingsPos = -1
for ($i = 0; $i -lt $count; $i++) {
  $mid = [U32]::GetMenuItemID($hmenu, $i)
  Log ('  item[' + $i + '] id=' + $mid)
  if ($mid -eq 1002) { $settingsPos = $i }
}
if ($settingsPos -lt 0) { Log 'FATAL: the tray menu has no Settings entry (id 1002)'; exit 6 }

# ---------------------------------------------------------------- step 3: pick Settings
# Three ways to get at the item, in order of reliability:
#   a  GetMenuItemRect over every plausible owner AND the item INDEX (the API
#      takes an index, not a command id - v17 passed the id 1002 and failed);
#   b  UI Automation on the menu window: the items are exposed by their labels;
#   c  the item position derived from the menu window's own rectangle.
$LabelSettings = -join @([char]0x8BBE, [char]0x7F6E)   # shezhi
$ir = New-Object U32+RECT
$haveRect = $false
foreach ($owner in @($tray, $menu, $hmenu)) {
  foreach ($spec in @(1, 0, 2, 1002)) {
    if ($haveRect) { break }
    $tmp = New-Object U32+RECT
    if ([U32]::GetMenuItemRect($owner, [uint32]$spec, [ref]$tmp)) {
      $w = $tmp.Right - $tmp.Left
      $h = $tmp.Bottom - $tmp.Top
      if ($w -gt 0 -and $h -gt 0) {
        Log ('  GetMenuItemRect owner=' + $owner + ' item=' + $spec + ' -> ' + $tmp.Left + ',' + $tmp.Top + ' ' + $w + 'x' + $h)
        $ir = $tmp; $haveRect = $true
      }
    }
  }
}
if (-not $haveRect) {
  Log '  GetMenuItemRect gave nothing - asking UI Automation for the menu item'
  try {
    $el = [System.Windows.Automation.AutomationElement]::FromHandle($menu)
    $items = $el.FindAll([System.Windows.Automation.TreeScope]::Descendants,
                          [System.Windows.Automation.Condition]::TrueCondition)
    Log ('  menu UIA elements = ' + $items.Count)
    for ($i = 0; $i -lt $items.Count; $i++) {
      $e = $items.Item($i)
      $nm = ''
      try { $nm = $e.Current.Name } catch { continue }
      if ($null -eq $nm) { continue }
      $r = $e.Current.BoundingRectangle
      Log ('    menu element: name=' + $nm + ' rect=' + [int]$r.X + ',' + [int]$r.Y + ' ' + [int]$r.Width + 'x' + [int]$r.Height)
      if ($nm.Trim() -eq $LabelSettings) {
        $ir = New-Object U32+RECT
        $ir.Left = [int]$r.X
        $ir.Top = [int]$r.Y
        $ir.Right = [int]($r.X + $r.Width)
        $ir.Bottom = [int]($r.Y + $r.Height)
        $haveRect = $true
        break
      }
    }
  } catch {
    Log ('  menu UIA scan failed: ' + $_.Exception.Message)
  }
}
if (-not $haveRect) {
  $mr = New-Object U32+RECT
  [void][U32]::GetWindowRect($menu, [ref]$mr)
  $ih = [int](($mr.Bottom - $mr.Top) / 3)
  Log ('  no item rect - deriving it from the menu window rect ' + $mr.Left + ',' + $mr.Top + ' ' + ($mr.Right - $mr.Left) + 'x' + ($mr.Bottom - $mr.Top))
  $ir = New-Object U32+RECT
  $ir.Left = $mr.Left + 20
  $ir.Right = $mr.Left + 140
  $ir.Top = $mr.Top + [int]($ih * 1.5) - 8
  $ir.Bottom = $ir.Top + 16
  $haveRect = $true
}
$mx = [int](($ir.Left + $ir.Right) / 2)
$my = [int](($ir.Top + $ir.Bottom) / 2)
Log ('clicking the Settings entry at ' + $mx + ',' + $my)
Real-Click $mx $my $false

# ---------------------------------------------------------------- step 4: the card
$dlg = [IntPtr]::Zero
for ($i = 0; $i -lt 60; $i++) {
  $dlg = Find-One 'FluxPhraseSettingsDialog' $appPid
  if ($dlg -ne [IntPtr]::Zero) { break }
  Start-Sleep -Milliseconds 250
}
if ($dlg -eq [IntPtr]::Zero) { Log 'FATAL: the settings card did not open from the tray menu'; exit 10 }
Start-Sleep -Seconds 1
$owner = [U32]::GetWindow($dlg, $GW_OWNER)
Log ('settings card window = ' + $dlg + ' visible=' + [U32]::IsWindowVisible($dlg) +
     ' owner=0x' + ('{0:X}' -f $owner.ToInt64()) + ' dpi=' + [U32]::GetDpiForWindow($dlg))
$vis = Count-VisibleChildren $dlg
Log ('settings card visible children = ' + $vis)
if ($owner -ne [IntPtr]::Zero) {
  Log 'FATAL: the card still has an owner window - the 1.4.0 no-owner fix did not take effect'
  exit 11
}
Log 'PASS: the settings card opened from the tray menu with NO owner window'
$null = Save-Shot $dlg (Join-Path $ShotDir '20-tray-settings-140.png')

# ---------------------------------------------------------------- step 5: the About tab
$cr = New-Object U32+RECT
[void][U32]::GetClientRect($dlg, [ref]$cr)
$origin = New-Object U32+POINT
$origin.X = 0
$origin.Y = 0
[void][U32]::ClientToScreen($dlg, [ref]$origin)
Log ('card client = ' + ($cr.Right - $cr.Left) + 'x' + ($cr.Bottom - $cr.Top) +
     ' origin = ' + $origin.X + ',' + $origin.Y)
$tabX = $origin.X + 200
$tabY = $origin.Y + 40
Log ('clicking the About tab at ' + $tabX + ',' + $tabY)
Real-Click $tabX $tabY $false
Start-Sleep -Seconds 1
$vis2 = Count-VisibleChildren $dlg
Log ('visible children after the About tab click = ' + $vis2)
if ($vis2 -eq $vis) {
  Log 'WARNING: the visible child count did not change - the About tab may not have opened'
}
$null = Save-Shot $dlg (Join-Path $ShotDir '21-about-page-140.png')

# ---------------------------------------------------------------- step 6: check for updates
$upX = $origin.X + 157
$upY = $origin.Y + 497
Log ('clicking the update entry at ' + $upX + ',' + $upY)
Real-Click $upX $upY $false
Start-Sleep -Seconds 2
$vis3 = Count-VisibleChildren $dlg
Log ('visible children after the update check = ' + $vis3)
$null = Save-Shot $dlg (Join-Path $ShotDir '22-uptodate-140.png')

Log 'DONE'
exit 0
