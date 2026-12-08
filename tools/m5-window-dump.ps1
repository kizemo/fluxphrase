# m5-window-dump.ps1
# 枚举某个进程的所有顶层窗口（+ 其子窗口），输出类名/可见性/矩形/属主。
# 用途：取证「面板隐藏后阴影带是否仍可见」等 UI 残留问题。
#
# 用法：
#   pwsh -NoProfile -File tools\m5-window-dump.ps1 -ProcessId 1234 [-OutPath xxx.txt]
param(
  [Parameter(Mandatory = $true)][int]$ProcessId,
  [string]$OutPath = ''
)

$ErrorActionPreference = 'Stop'

Add-Type -TypeDefinition @'
using System;
using System.Text;
using System.Runtime.InteropServices;
public static class W32Dump {
  public delegate bool EnumProc(IntPtr hwnd, IntPtr lParam);
  [DllImport("user32.dll")] public static extern bool EnumWindows(EnumProc cb, IntPtr p);
  [DllImport("user32.dll")] public static extern bool EnumChildWindows(IntPtr parent, EnumProc cb, IntPtr p);
  [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern int GetClassNameW(IntPtr h, StringBuilder sb, int n);
  [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern int GetWindowTextW(IntPtr h, StringBuilder sb, int n);
  [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
  [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
  [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
  [DllImport("user32.dll")] public static extern IntPtr GetWindow(IntPtr h, uint cmd);
  [DllImport("user32.dll")] public static extern IntPtr GetParent(IntPtr h);
  [StructLayout(LayoutKind.Sequential)] public struct RECT { public int Left, Top, Right, Bottom; }
}
'@

function Get-Info([IntPtr]$h) {
  $cn = New-Object System.Text.StringBuilder 256
  [void][W32Dump]::GetClassNameW($h, $cn, 256)
  $tt = New-Object System.Text.StringBuilder 256
  [void][W32Dump]::GetWindowTextW($h, $tt, 256)
  $rc = New-Object W32Dump+RECT
  [void][W32Dump]::GetWindowRect($h, [ref]$rc)
  $owner = [W32Dump]::GetWindow($h, 4)   # GW_OWNER
  $parent = [W32Dump]::GetParent($h)
  [PSCustomObject]@{
    Hwnd = ('0x{0:X}' -f $h.ToInt64())
    Class = $cn.ToString()
    Title = $tt.ToString()
    Visible = [W32Dump]::IsWindowVisible($h)
    Rect = ('{0},{1},{2},{3}' -f $rc.Left, $rc.Top, $rc.Right, $rc.Bottom)
    Owner = ('0x{0:X}' -f $owner.ToInt64())
    Parent = ('0x{0:X}' -f $parent.ToInt64())
  }
}

$rows = New-Object System.Collections.Generic.List[object]

$cb = [W32Dump+EnumProc]{
  param($h, $l)
  $procId = 0
  [void][W32Dump]::GetWindowThreadProcessId($h, [ref]$procId)
  if ($procId -eq $ProcessId) {
    $info = Get-Info $h
    $info | Add-Member -NotePropertyName Kind -NotePropertyValue 'TOP' -PassThru |
      ForEach-Object { $rows.Add($_) }
    $cb2 = [W32Dump+EnumProc]{
      param($ch, $l2)
      $ci = Get-Info $ch
      $ci | Add-Member -NotePropertyName Kind -NotePropertyValue 'CHILD' -PassThru |
        ForEach-Object { $rows.Add($_) }
      return $true
    }
    [void][W32Dump]::EnumChildWindows($h, $cb2, [IntPtr]::Zero)
  }
  return $true
}
[void][W32Dump]::EnumWindows($cb, [IntPtr]::Zero)

$out = "=== windows of pid $ProcessId @ $(Get-Date -Format 'MM-dd HH:mm:ss') ==="
foreach ($r in $rows) {
  $out += "`n{0,-5} {1,-8} vis={2,-5} rect=({3,-28}) owner={4,-10} parent={5,-10} class={6}" -f `
    $r.Kind, $r.Hwnd, $r.Visible, $r.Rect, $r.Owner, $r.Parent, $r.Class
}
$out += "`n--- summary ---"
$out += "`ntop=" + (($rows | Where-Object { $_.Kind -eq 'TOP' }).Count) +
        " child=" + (($rows | Where-Object { $_.Kind -eq 'CHILD' }).Count) +
        " visible_top=" + (($rows | Where-Object { $_.Kind -eq 'TOP' -and $_.Visible }).Count)
$out += "`nvisible rows:"
foreach ($r in ($rows | Where-Object { $_.Visible })) {
  $out += "`n  " + ($r | Out-String -Width 200).Trim()
}

if ($OutPath) {
  $dir = Split-Path -Parent $OutPath
  if ($dir -and -not (Test-Path $dir)) { New-Item -ItemType Directory -Path $dir -Force | Out-Null }
  Set-Content -Path $OutPath -Value $out -Encoding UTF8
}
Write-Output $out
