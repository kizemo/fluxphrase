# FluxPhrase 1.4.0 GUI end-to-end probe (ASCII only: Windows PowerShell 5.1 reads
# .ps1 as ANSI unless there is a BOM, and non-ASCII bytes break the parse).
# Drives the real menu commands in the installed app against a synthetic fixture
# data dir (the real phrases.yaml is never used):
#   phase A  WM_COMMAND 1002 (export) -> save dialog -> type path -> Save
#            -> the exported file really appears on disk
#   phase B  WM_COMMAND 1001 (import) -> open dialog -> type path -> Open
#            -> confirm task dialog (merge stats) -> click Yes
#            -> list is refreshed (LVM_GETITEMCOUNT) and the library on disk
#               still holds every phrase
# Only synthetic files are written; nothing of the user is touched.

param(
  [string]$ExePath = 'D:\Program Files\FluxPhrase\FluxPhrase.exe',
  [string]$DataDir = 'F:\soft\00selfmade\fluxphrase\reports\fixture-1.4.0\src-lib',
  [string]$WorkDir = 'F:\soft\00selfmade\fluxphrase\reports\fixture-1.4.0',
  [string]$OutFile = 'F:\soft\00selfmade\fluxphrase\reports\release-v1.4.0-gui-flow.txt'
)

$ErrorActionPreference = 'Stop'
Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
using System.Text;
public static class GuiProbe {
  public delegate bool EnumProc(IntPtr h, IntPtr l);
  [StructLayout(LayoutKind.Sequential)] public struct RECT { public int Left, Top, Right, Bottom; }
  [StructLayout(LayoutKind.Sequential)] public struct GUITHREADINFO {
    public int cbSize; public uint flags;
    public IntPtr hwndActive, hwndFocus, hwndCapture, hwndMenuOwner, hwndMoveSize, hwndCaret;
    public RECT rcCaret;
  }
  [DllImport("user32.dll")] public static extern bool EnumWindows(EnumProc cb, IntPtr l);
  [DllImport("user32.dll")] public static extern bool EnumChildWindows(IntPtr parent, EnumProc cb, IntPtr l);
  [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern int GetClassNameW(IntPtr h, StringBuilder sb, int n);
  [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern int GetWindowTextW(IntPtr h, StringBuilder sb, int n);
  [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
  [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, IntPtr pid);
  [DllImport("user32.dll")] public static extern bool PostMessageW(IntPtr h, uint msg, IntPtr wp, IntPtr lp);
  [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
  [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
  [DllImport("user32.dll")] public static extern bool GetGUIThreadInfo(uint idThread, ref GUITHREADINFO gti);
  [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern IntPtr SendMessageW(IntPtr h, uint msg, IntPtr wp, string wp2);
  [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern IntPtr SendMessageW(IntPtr h, uint msg, IntPtr wp, StringBuilder wp2);
  [DllImport("user32.dll")] public static extern IntPtr SendMessageW(IntPtr h, uint msg, IntPtr wp, IntPtr lp);
  public static IntPtr FocusOf(IntPtr dlg) {
    uint tid = GetWindowThreadProcessId(dlg, IntPtr.Zero);
    GUITHREADINFO gti = new GUITHREADINFO();
    gti.cbSize = Marshal.SizeOf(typeof(GUITHREADINFO));
    if (GetGUIThreadInfo(tid, ref gti)) return gti.hwndFocus;
    return IntPtr.Zero;
  }
}
'@

function Get-ProcWindows([int]$TargetPid) {
  $list = [System.Collections.ArrayList]::new()
  $cb = [GuiProbe+EnumProc] {
    param([IntPtr]$h, [IntPtr]$l)
    $sb = [System.Text.StringBuilder]::new(256)
    [void][GuiProbe]::GetClassNameW($h, $sb, 256)
    $tb = [System.Text.StringBuilder]::new(256)
    [void][GuiProbe]::GetWindowTextW($h, $tb, 256)
    [uint32]$p = 0
    [void][GuiProbe]::GetWindowThreadProcessId($h, [ref]$p)
    [void]$list.Add([pscustomobject]@{ H = $h; Class = $sb.ToString(); Title = $tb.ToString(); Owner = [int]$p })
    return $true
  }
  [void][GuiProbe]::EnumWindows($cb, [IntPtr]::Zero)
  return @($list | Where-Object { $_.Owner -eq $TargetPid })
}

function Get-Descendants([IntPtr]$Parent) {
  $list = [System.Collections.ArrayList]::new()
  $cb = [GuiProbe+EnumProc] {
    param([IntPtr]$h, [IntPtr]$l)
    $sb = [System.Text.StringBuilder]::new(256)
    [void][GuiProbe]::GetClassNameW($h, $sb, 256)
    $tb = [System.Text.StringBuilder]::new(256)
    [void][GuiProbe]::GetWindowTextW($h, $tb, 256)
    [void]$list.Add([pscustomobject]@{ H = $h; Class = $sb.ToString(); Title = $tb.ToString() })
    return $true
  }
  [void][GuiProbe]::EnumChildWindows($Parent, $cb, [IntPtr]::Zero)
  return @($list)
}

$lines = [System.Collections.ArrayList]::new()
function Say([string]$s) { [void]$lines.Add($s); Write-Host $s }

function Find-Dialog([int]$TargetPid, [int]$WaitMs) {
  $sw = [Diagnostics.Stopwatch]::StartNew()
  while ($sw.ElapsedMilliseconds -lt $WaitMs) {
    $d = @(Get-ProcWindows $TargetPid | Where-Object { $_.Class -eq '#32770' })
    if ($d.Count -gt 0) { return $d[0] }
    Start-Sleep -Milliseconds 150
  }
  return $null
}

function Get-ClassName([IntPtr]$h) {
  $sb = [System.Text.StringBuilder]::new(128)
  [void][GuiProbe]::GetClassNameW($h, $sb, 128)
  return $sb.ToString()
}

# The file-name box is the Edit inside the ComboBoxEx32 of the common dialog.
# (The focused control may be the search box, which is NOT the file-name box.)
function Get-FileNameEdit($children, $dlg) {
  $combo = $children | Where-Object { $_.Class -eq 'ComboBoxEx32' } | Select-Object -First 1
  if ($null -ne $combo) {
    $best = $null
    $bestTop = -1
    foreach ($c in Get-Descendants $combo.H) {
      if ($c.Class -notmatch '^Edit$') { continue }
      $r = New-Object GuiProbe+RECT
      [void][GuiProbe]::GetWindowRect($c.H, [ref]$r)
      if ($r.Top -gt $bestTop) { $bestTop = $r.Top; $best = $c }
    }
    if ($null -ne $best) { return $best }
  }
  $focus = [GuiProbe]::FocusOf($dlg.H)
  if ($focus -ne [IntPtr]::Zero) {
    $cls = Get-ClassName $focus
    Say("FOCUS_CLASS=$cls")
    if ($cls -match '^Edit$') { return [pscustomobject]@{ H = $focus; Class = $cls; Title = '' } }
  }
  $fallback = $null
  $bestTop = -1
  foreach ($c in $children) {
    if ($c.Class -notmatch 'Edit' -or $c.Class -eq 'SearchEditBoxWrapperClass') { continue }
    $r = New-Object GuiProbe+RECT
    [void][GuiProbe]::GetWindowRect($c.H, [ref]$r)
    if ($r.Top -gt $bestTop) { $bestTop = $r.Top; $fallback = $c }
  }
  return $fallback
}

function Wait-DialogGone([int]$TargetPid, [int]$WaitMs) {
  $sw = [Diagnostics.Stopwatch]::StartNew()
  while ($sw.ElapsedMilliseconds -lt $WaitMs) {
    $d = @(Get-ProcWindows $TargetPid | Where-Object { $_.Class -eq '#32770' })
    if ($d.Count -eq 0) { return $true }
    Start-Sleep -Milliseconds 150
  }
  return $false
}

function Set-EditText([IntPtr]$edit, [string]$text) {
  [void][GuiProbe]::SendMessageW($edit, 0x000C, [IntPtr]::Zero, $text)
  $sb = [System.Text.StringBuilder]::new(1024)
  [void][GuiProbe]::SendMessageW($edit, 0x000D, [IntPtr]1024, $sb)
  return $sb.ToString()
}

function Find-Button($children, [string]$pattern) {
  $hit = $children | Where-Object { $_.Class -eq 'Button' -and $_.Title -match $pattern } | Select-Object -First 1
  if ($null -eq $hit) { $hit = $children | Where-Object { $_.Class -eq 'Button' -and $_.Title -match $pattern } | Select-Object -Last 1 }
  return $hit
}

function Wait-DialogReady([int]$TargetPid, [string]$ButtonPattern, [int]$WaitMs) {
  $sw = [Diagnostics.Stopwatch]::StartNew()
  while ($sw.ElapsedMilliseconds -lt $WaitMs) {
    foreach ($d in @(Get-ProcWindows $TargetPid | Where-Object { $_.Class -eq '#32770' })) {
      $kids = Get-Descendants $d.H
      $btn = Find-Button $kids $ButtonPattern
      $edit = Get-FileNameEdit $kids $d
      if ($null -ne $btn -and $null -ne $edit) {
        return [pscustomobject]@{ Dlg = $d; Kids = $kids; Btn = $btn; Edit = $edit }
      }
    }
    Start-Sleep -Milliseconds 200
  }
  return $null
}

$exportFile = Join-Path $WorkDir ("gui-export-" + (Get-Date -Format 'HHmmss') + ".yaml")
$env:FLUXPHRASE_INSTANCE_NAME = 'fluxphrase-gui-flow'
$proc = Start-Process -FilePath $ExePath -ArgumentList @('--data-dir', $DataDir) -PassThru
$env:FLUXPHRASE_INSTANCE_NAME = ''
try {
  Start-Sleep -Milliseconds 3000
  if ($proc.HasExited) { Say("FAIL instance exited early code=$($proc.ExitCode)"); exit 1 }
  $targetPid = $proc.Id
  Say("PID=$targetPid")
  $tops = Get-ProcWindows $targetPid
  $mgr = ($tops | Where-Object { $_.Class -eq 'FluxPhraseManagerWindow' } | Select-Object -First 1)
  $list = $null
  foreach ($t in $tops) {
    $kids = Get-Descendants $t.H
    if ($null -eq $list) { $list = $kids | Where-Object { $_.Class -eq 'SysListView32' } | Select-Object -First 1 }
  }
  if ($null -eq $mgr -or $null -eq $list) { Say('FAIL manager window or list not found'); exit 1 }
  Say("MGR=$($mgr.H) LIST=$($list.H)")

  # ---------- phase A : export ----------
  [void][GuiProbe]::PostMessageW($mgr.H, 0x0111, [IntPtr]1002, [IntPtr]::Zero)
  $readyA = Wait-DialogReady $targetPid '&S|Save' 8000
  if ($null -eq $readyA) { Say('A RESULT=FAIL (save dialog not ready)'); exit 1 }
  $dlg = $readyA.Dlg
  Say("A DIALOG title='$($dlg.Title)' FG=$([GuiProbe]::GetForegroundWindow()) DLG=$($dlg.H)")
  $edit = $readyA.Edit
  $saveBtn = $readyA.Btn
  Say("A EDIT_CLASS=$($edit.Class) SAVE_BTN='$($saveBtn.Title)'")
  $got = Set-EditText $edit.H $exportFile
  Say("A EDIT_TEXT_READBACK='$got'")
  [void][GuiProbe]::SendMessageW($saveBtn.H, 0x00F5, [IntPtr]::Zero, [IntPtr]::Zero)
  Start-Sleep -Milliseconds 1500
  # after Save the file dialog closes and the app shows a result dialog
  foreach ($d in @(Get-ProcWindows $targetPid | Where-Object { $_.Class -eq '#32770' })) {
    if ($d.H -eq $dlg.H) { continue }
    Say("A RESULT_DIALOG title='$($d.Title)'")
    $dk = Get-Descendants $d.H
    foreach ($c in $dk) { if ($c.Title -ne '') { Say("A RESULT_DIALOG child class=$($c.Class) text='$($c.Title)'") } }
    $ok = $dk | Where-Object { $_.Class -eq 'Button' } | Select-Object -First 1
    if ($null -ne $ok) {
      [void][GuiProbe]::SendMessageW($ok.H, 0x00F5, [IntPtr]::Zero, [IntPtr]::Zero)
      Say('A RESULT_DIALOG_CLICKED=1')
    }
  }
  Start-Sleep -Milliseconds 800
  Say("A EXPORT_FILE=$exportFile EXISTS=" + (Test-Path -LiteralPath $exportFile))
  if (Test-Path -LiteralPath $exportFile) {
    Say("A EXPORT_BYTES=" + (Get-Item -LiteralPath $exportFile).Length)
  }

  # ---------- phase B : import ----------
  [void][GuiProbe]::PostMessageW($mgr.H, 0x0111, [IntPtr]1001, [IntPtr]::Zero)
  $readyB = Wait-DialogReady $targetPid '&O|Open' 8000
  if ($null -eq $readyB) { Say('B RESULT=FAIL (open dialog not ready)'); exit 1 }
  $dlg2 = $readyB.Dlg
  Say("B DIALOG title='$($dlg2.Title)'")
  $edit2 = $readyB.Edit
  $openBtn = $readyB.Btn
  Say("B EDIT_CLASS=$($edit2.Class) OPEN_BTN='$($openBtn.Title)'")
  $got2 = Set-EditText $edit2.H $exportFile
  Say("B EDIT_TEXT_READBACK='$got2'")
  [void][GuiProbe]::SendMessageW($openBtn.H, 0x00F5, [IntPtr]::Zero, [IntPtr]::Zero)
  Start-Sleep -Milliseconds 2200

  $conf = Find-Dialog $targetPid 6000
  if ($null -eq $conf) {
    Say('B RESULT=FAIL (no confirm task dialog)')
  } else {
    Say("B CONFIRM title='$($conf.Title)'")
    $ckids = Get-Descendants $conf.H
    foreach ($c in $ckids) {
      if ($c.Title -ne '') { Say("B CONFIRM child class=$($c.Class) text='$($c.Title)'") }
    }
    $yes = Find-Button $ckids '&Y|Yes'
    if ($null -eq $yes) { Say('B RESULT=FAIL (yes button not found)') }
    else {
      [void][GuiProbe]::SendMessageW($yes.H, 0x00F5, [IntPtr]::Zero, [IntPtr]::Zero)
      Start-Sleep -Milliseconds 2200
      Say('B CONFIRM_CLICKED=1')
    }
  }
  $count = [GuiProbe]::SendMessageW($list.H, 0x100C, [IntPtr]::Zero, [IntPtr]::Zero)
  Say("B LIST_ITEM_COUNT=$count")
  $lib = Join-Path $DataDir 'phrases.yaml'
  Say("B LIB_BYTES=" + (Get-Item -LiteralPath $lib).Length)
}
finally {
  if (-not $proc.HasExited) { Stop-Process -Id $proc.Id -Force }
  $env:FLUXPHRASE_INSTANCE_NAME = ''
}

Say('')
Say('# expectation: export file appears on disk, confirm dialog shows merge stats, list stays complete')
[System.IO.File]::AppendAllText($OutFile, "# run " + (Get-Date -Format 'yyyy-MM-dd HH:mm:ss') + "`r`n" + ($lines -join "`r`n") + "`r`n", (New-Object System.Text.UTF8Encoding($false)))
Say("WROTE=$OutFile")
