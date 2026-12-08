#requires -Version 7
# Verify that the tray context menu actually pops up.
# Starts a throwaway instance of the given exe (isolated instance name), posts the
# tray right-button callback, then enumerates the popup menu window of that process
# (#32768) and reads the three item labels. The instance is always killed.
#
# Why this shape: the menu is modal inside TrackPopupMenuEx, so the target process
# blocks until the menu closes -- enumerating from this process is the only way to
# observe it. A cross-process window handle for TrackPopupMenuEx never works, which
# is exactly the bug this probe guards against.

param(
  [Parameter(Mandatory = $true)][string]$ExePath,
  [string]$InstanceName = 'tray-menu-verify',
  [int]$WaitMs = 500
)

$ErrorActionPreference = 'Stop'
if (-not (Test-Path -LiteralPath $ExePath)) { throw "exe not found: $ExePath" }

Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
using System.Text;
public static class TrayProbe {
  public delegate bool EnumProc(IntPtr h, IntPtr l);
  [DllImport("user32.dll")] public static extern bool EnumWindows(EnumProc cb, IntPtr l);
  [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern int GetClassNameW(IntPtr h, StringBuilder sb, int n);
  [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
  [DllImport("user32.dll")] public static extern bool PostMessageW(IntPtr h, uint msg, IntPtr wp, IntPtr lp);
  [DllImport("user32.dll")] public static extern IntPtr SendMessageW(IntPtr h, uint msg, IntPtr wp, IntPtr lp);
  [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern uint GetMenuStringW(IntPtr m, uint item, StringBuilder sb, int n, uint flags);
  [DllImport("user32.dll")] public static extern int GetMenuItemCount(IntPtr m);
}
'@

function Get-ProcWindows([int]$TargetPid) {
  $list = [System.Collections.ArrayList]::new()
  $cb = [TrayProbe+EnumProc] {
    param([IntPtr]$h, [IntPtr]$l)
    $sb = [System.Text.StringBuilder]::new(256)
    [void][TrayProbe]::GetClassNameW($h, $sb, 256)
    [uint32]$p = 0
    [void][TrayProbe]::GetWindowThreadProcessId($h, [ref]$p)
    [void]$list.Add([pscustomobject]@{ H = $h; Class = $sb.ToString(); Owner = [int]$p })
    return $true
  }
  [void][TrayProbe]::EnumWindows($cb, [IntPtr]::Zero)
  return @($list | Where-Object { $_.Owner -eq $TargetPid })
}

$env:FLUXPHRASE_INSTANCE_NAME = $InstanceName
$proc = Start-Process -FilePath $ExePath -PassThru
$env:FLUXPHRASE_INSTANCE_NAME = ''
try {
  Start-Sleep -Milliseconds 2500
  if ($proc.HasExited) { throw "instance exited early, code $($proc.ExitCode)" }
  $procId = $proc.Id

  $tray = (Get-ProcWindows $procId | Where-Object { $_.Class -eq 'FluxPhraseTrayHost' } | Select-Object -First 1).H
  if ($null -eq $tray -or $tray -eq [IntPtr]::Zero) { throw "FluxPhraseTrayHost window not found for pid $procId" }
  "PID=$procId TRAY=$tray"

  # WM_APP+1 (tray callback) with WM_RBUTTONUP in lParam.
  $posted = [TrayProbe]::PostMessageW($tray, 0x8001, [IntPtr]::Zero, [IntPtr]0x0205)
  "POSTED=$posted"
  Start-Sleep -Milliseconds $WaitMs

  $menus = @(Get-ProcWindows $procId | Where-Object { $_.Class -eq '#32768' })
  "MENU_WINDOWS=$($menus.Count)"
  foreach ($m in $menus) {
    $hm = [TrayProbe]::SendMessageW($m.H, 0x01E1, [IntPtr]::Zero, [IntPtr]::Zero)  # MN_GETHMENU
    $count = [TrayProbe]::GetMenuItemCount($hm)
    "HMENU=$hm ITEMS=$count"
    for ($i = 0; $i -lt $count; $i++) {
      $text = [System.Text.StringBuilder]::new(128)
      [void][TrayProbe]::GetMenuStringW($hm, [uint32]$i, $text, 128, 0x400)  # MF_BYPOSITION
      "ITEM[$i]=$($text.ToString())"
    }
  }
  if ($menus.Count -eq 0) { 'RESULT=FAIL (no popup menu window)' }
  elseif ($menus.Count -gt 0) { 'RESULT=PASS (popup menu window present)' }
}
finally {
  if (-not $proc.HasExited) { Stop-Process -Id $proc.Id -Force }
  $env:FLUXPHRASE_INSTANCE_NAME = ''
}