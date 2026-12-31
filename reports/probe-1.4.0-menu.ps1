# FluxPhrase 1.4.0 manager context-menu probe (ASCII only on purpose:
# Windows PowerShell 5.1 reads .ps1 as ANSI unless there is a BOM).
# One isolated instance, synthetic fixture dir (real phrases.yaml never touched):
#   phase 1  select the first tree category (WM_LBUTTONDOWN/UP on the tree)
#            -> the phrase list becomes non-empty and visible
#   phase 2  right-click the phrase list   -> list context menu
#   phase 3  right-click the category tree -> tree context menu
# The popup menu window (#32768) lives in the app process, which blocks inside
# TrackPopupMenuEx, so the items are read from outside: labels + command ids.
# Read-only: no menu item is ever activated.

param(
  [string]$ExePath = 'D:\Program Files\FluxPhrase\FluxPhrase.exe',
  [string]$DataDir = 'F:\soft\00selfmade\fluxphrase\reports\fixture-1.4.0\src-lib',
  [string]$OutFile = 'F:\soft\00selfmade\fluxphrase\reports\release-v1.4.0-menu-probe.txt'
)

$ErrorActionPreference = 'Stop'
if (-not (Test-Path -LiteralPath $ExePath)) { throw "exe not found: $ExePath" }
if (-not (Test-Path -LiteralPath $DataDir)) { throw "data dir not found: $DataDir" }

Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
using System.Text;
public static class MenuProbe {
  public delegate bool EnumProc(IntPtr h, IntPtr l);
  [DllImport("user32.dll")] public static extern bool EnumWindows(EnumProc cb, IntPtr l);
  [DllImport("user32.dll")] public static extern bool EnumChildWindows(IntPtr parent, EnumProc cb, IntPtr l);
  [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern int GetClassNameW(IntPtr h, StringBuilder sb, int n);
  [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern int GetWindowTextW(IntPtr h, StringBuilder sb, int n);
  [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
  [DllImport("user32.dll")] public static extern bool PostMessageW(IntPtr h, uint msg, IntPtr wp, IntPtr lp);
  [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
  [DllImport("user32.dll")] public static extern IntPtr SendMessageW(IntPtr h, uint msg, IntPtr wp, IntPtr lp);
  [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern uint GetMenuStringW(IntPtr m, uint item, StringBuilder sb, int n, uint flags);
  [DllImport("user32.dll")] public static extern int GetMenuItemCount(IntPtr m);
  [DllImport("user32.dll")] public static extern uint GetMenuItemID(IntPtr m, int pos);
}
'@

function Get-ProcWindows([int]$TargetPid) {
  $list = [System.Collections.ArrayList]::new()
  $cb = [MenuProbe+EnumProc] {
    param([IntPtr]$h, [IntPtr]$l)
    $sb = [System.Text.StringBuilder]::new(256)
    [void][MenuProbe]::GetClassNameW($h, $sb, 256)
    $tb = [System.Text.StringBuilder]::new(256)
    [void][MenuProbe]::GetWindowTextW($h, $tb, 256)
    [uint32]$p = 0
    [void][MenuProbe]::GetWindowThreadProcessId($h, [ref]$p)
    [void]$list.Add([pscustomobject]@{ H = $h; Class = $sb.ToString(); Title = $tb.ToString(); Owner = [int]$p })
    return $true
  }
  [void][MenuProbe]::EnumWindows($cb, [IntPtr]::Zero)
  return @($list | Where-Object { $_.Owner -eq $TargetPid })
}

function Get-Descendants([IntPtr]$Parent) {
  $list = [System.Collections.ArrayList]::new()
  $cb = [MenuProbe+EnumProc] {
    param([IntPtr]$h, [IntPtr]$l)
    $sb = [System.Text.StringBuilder]::new(256)
    [void][MenuProbe]::GetClassNameW($h, $sb, 256)
    $tb = [System.Text.StringBuilder]::new(256)
    [void][MenuProbe]::GetWindowTextW($h, $tb, 256)
    [void]$list.Add([pscustomobject]@{ H = $h; Class = $sb.ToString(); Title = $tb.ToString() })
    return $true
  }
  [void][MenuProbe]::EnumChildWindows($Parent, $cb, [IntPtr]::Zero)
  return @($list)
}

$lines = [System.Collections.ArrayList]::new()
function Say([string]$s) { [void]$lines.Add($s); Write-Host $s }

function Dump-Menus([int]$TargetPid, [string]$Phase) {
  $menus = @(Get-ProcWindows $TargetPid | Where-Object { $_.Class -eq '#32768' })
  Say("[$Phase] MENU_WINDOWS=$($menus.Count)")
  if ($menus.Count -eq 0) { Say("[$Phase] RESULT=FAIL (no popup menu window)"); return $false }
  foreach ($m in $menus) {
    $hm = [MenuProbe]::SendMessageW($m.H, 0x01E1, [IntPtr]::Zero, [IntPtr]::Zero)
    $count = [MenuProbe]::GetMenuItemCount($hm)
    Say("[$Phase] HMENU=$hm ITEMS=$count")
    for ($i = 0; $i -lt $count; $i++) {
      $text = [System.Text.StringBuilder]::new(256)
      [void][MenuProbe]::GetMenuStringW($hm, [uint32]$i, $text, 256, 0x400)
      $id = [MenuProbe]::GetMenuItemID($hm, $i)
      Say("[$Phase] ITEM[$i] id=$id text='$($text.ToString())'")
    }
  }
  Say("[$Phase] RESULT=PASS")
  return $true
}

function Right-Click([IntPtr]$Control, [int]$X, [int]$Y) {
  $lp = [IntPtr](($Y -shl 16) -bor $X)
  [void][MenuProbe]::PostMessageW($Control, 0x0204, [IntPtr]::Zero, $lp)   # WM_RBUTTONDOWN
  Start-Sleep -Milliseconds 150
  [void][MenuProbe]::PostMessageW($Control, 0x0205, [IntPtr]::Zero, $lp)   # WM_RBUTTONUP
}

$env:FLUXPHRASE_INSTANCE_NAME = 'fluxphrase-menu-probe'
$proc = Start-Process -FilePath $ExePath -ArgumentList @('--data-dir', $DataDir) -PassThru
$env:FLUXPHRASE_INSTANCE_NAME = ''
try {
  Start-Sleep -Milliseconds 3000
  if ($proc.HasExited) { Say("FAIL instance exited early code=$($proc.ExitCode)"); exit 1 }
  $targetPid = $proc.Id
  Say("PID=$targetPid")
  $tops = Get-ProcWindows $targetPid
  Say("TOP_WINDOWS=" + (($tops | ForEach-Object { $_.Class }) -join ','))

  $list = $null
  $tree = $null
  $mgr = $null
  foreach ($t in $tops) {
    if ($t.Class -eq 'FluxPhraseManagerWindow') { $mgr = $t.H }
    $kids = Get-Descendants $t.H
    if ($null -eq $list) { $list = $kids | Where-Object { $_.Class -eq 'SysListView32' } | Select-Object -First 1 }
    if ($null -eq $tree) { $tree = $kids | Where-Object { $_.Class -eq 'SysTreeView32' } | Select-Object -First 1 }
    if ($null -ne $list -and $null -ne $tree -and $null -ne $mgr) { break }
  }
  if ($null -eq $list -or $null -eq $tree) { Say("FAIL controls not found (list=$($null -ne $list) tree=$($null -ne $tree))"); exit 1 }
  Say("LIST=$($list.H) TREE=$($tree.H)")

  # phase 1: select the first tree category so the phrase list has rows
  $lpTree = [IntPtr]((12 -shl 16) -bor 20)
  [void][MenuProbe]::PostMessageW($tree.H, 0x0201, [IntPtr]::Zero, $lpTree)   # WM_LBUTTONDOWN
  Start-Sleep -Milliseconds 120
  [void][MenuProbe]::PostMessageW($tree.H, 0x0202, [IntPtr]::Zero, $lpTree)   # WM_LBUTTONUP
  Start-Sleep -Milliseconds 800
  Say("LIST_VISIBLE_AFTER_SELECT=" + [MenuProbe]::IsWindowVisible($list.H))

  # phase 2: right-click the phrase list (synthetic first, then a guarded real
  # mouse click that is only allowed when the list really is the window under
  # the cursor, so nothing of the user's own window can be clicked by accident)
  Right-Click $list.H 60 12
  Start-Sleep -Milliseconds 1200
  $listOk = Dump-Menus $targetPid 'list-synthetic'
  if (-not $listOk) {
    Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
using System.Text;
public static class MouseProbe {
  [StructLayout(LayoutKind.Sequential)] public struct RECT { public int Left, Top, Right, Bottom; }
  [StructLayout(LayoutKind.Sequential)] public struct POINT { public int X, Y; }
  [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
  [DllImport("user32.dll")] public static extern IntPtr WindowFromPoint(POINT p);
  [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
  [DllImport("user32.dll")] public static extern bool GetCursorPos(out POINT p);
  [DllImport("user32.dll")] public static extern void mouse_event(uint f, int dx, int dy, uint d, IntPtr e);
  public static string RealRightClick(IntPtr target, int dx, int dy) {
    RECT r; GetWindowRect(target, out r);
    int x = r.Left + dx, y = r.Top + dy;
    POINT saved; GetCursorPos(out saved);
    IntPtr hit = WindowFromPoint(new POINT { X = x, Y = y });
    if (hit != target) return "SKIP hit=" + hit + " target=" + target + " point=" + x + "," + y;
    SetCursorPos(x, y);
    System.Threading.Thread.Sleep(300);
    mouse_event(0x0008, 0, 0, 0, IntPtr.Zero);
    System.Threading.Thread.Sleep(140);
    mouse_event(0x0010, 0, 0, 0, IntPtr.Zero);
    System.Threading.Thread.Sleep(200);
    SetCursorPos(saved.X, saved.Y);
    return "CLICKED at " + x + "," + y;
  }
}
'@
    foreach ($cand in @(@(10, 8), @(10, 20), @(10, 40), @(200, 10), @(400, 12), @(60, 12), @(60, 30))) {
      Say("REAL_MOUSE=" + [MouseProbe]::RealRightClick($list.H, $cand[0], $cand[1]))
      Start-Sleep -Milliseconds 1200
      $listOk = Dump-Menus $targetPid ("list-real-mouse-" + $cand[0] + "x" + $cand[1])
      if ($listOk) { break }
    }
  }
  if ($listOk) {
    # close the modal menu so the app can continue
    [void][MenuProbe]::PostMessageW($mgr, 0x001F, [IntPtr]::Zero, [IntPtr]::Zero)  # WM_CANCELMODE
    Start-Sleep -Milliseconds 400
  }

  # phase 3: right-click the category tree
  Right-Click $tree.H 20 12
  Start-Sleep -Milliseconds 1500
  $treeOk = Dump-Menus $targetPid 'tree'
  [void][MenuProbe]::PostMessageW($mgr, 0x001F, [IntPtr]::Zero, [IntPtr]::Zero)  # WM_CANCELMODE
  Start-Sleep -Milliseconds 500

  # phase 4: the menu command id reaches the window procedure and the common
  # file dialog really opens (dialog is cancelled right away -> no file chosen,
  # no library is touched)
  foreach ($pair in @(@('EXPORT', 1002), @('IMPORT', 1001))) {
    $tag = $pair[0]
    $cmdId = [int]$pair[1]
    [void][MenuProbe]::PostMessageW($mgr, 0x0111, [IntPtr]$cmdId, [IntPtr]::Zero)  # WM_COMMAND
    Start-Sleep -Milliseconds 1800
    $dlgs = @(Get-ProcWindows $targetPid | Where-Object { $_.Class -eq '#32770' })
    Say("[$tag] COMMAND=$cmdId DIALOGS=$($dlgs.Count)")
    foreach ($d in $dlgs) {
      $tb = [System.Text.StringBuilder]::new(256)
      [void][MenuProbe]::GetWindowTextW($d.H, $tb, 256)
      Say("[$tag] DIALOG title='$($tb.ToString())'")
      foreach ($c in Get-Descendants $d.H) {
        if ($c.Class -eq 'Static' -or $c.Class -eq 'Button' -or $c.Class -eq 'ComboBox' -or $c.Class -eq 'Edit') {
          Say("[$tag]   child class=$($c.Class) text='$($c.Title)'")
        }
      }
      [void][MenuProbe]::PostMessageW($d.H, 0x0010, [IntPtr]::Zero, [IntPtr]::Zero)  # WM_CLOSE
    }
    Start-Sleep -Milliseconds 800
  }

  Say('')
  Say("SUMMARY list_menu=$listOk tree_menu=$treeOk")
}
finally {
  if (-not $proc.HasExited) { Stop-Process -Id $proc.Id -Force }
  $env:FLUXPHRASE_INSTANCE_NAME = ''
}

Say('')
Say('# expectation: both menus contain id=1001 (import library) and id=1002 (export library)')
[System.IO.File]::AppendAllText($OutFile, "# run " + (Get-Date -Format 'yyyy-MM-dd HH:mm:ss') + "`r`n" + ($lines -join "`r`n") + "`r`n", (New-Object System.Text.UTF8Encoding($false)))
Say("WROTE=$OutFile")
