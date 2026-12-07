# M4 UI pixel verification for FluxPhrase (ASCII only).
#
# Checks (each with a negative control, so a criterion must FAIL on a broken state):
#   C1 search box text is vertically centered  (|ink center - control center| <= 3 logical px)
#   C2 search box text has a left margin       (ink left >= 30 logical px)
#   C3 selected phrase row uses light-blue bg  (RGB 230,240,254 covers the selected row)
#
# The app uses a MULTILINE edit for the search box, because EM_SETRECT is processed
# by multiline edit controls only (Microsoft docs). The app drives the formatting
# rectangle via EM_SETRECT (absolute coordinates, wParam = 0):
#   left  = left text margin (icon width + breathing room)
#   top   = (control height - line height) / 2  -> vertical centering
#   right = client width + 2048                 -> long text never wraps
#
# Measurement notes (both were real bugs in an earlier version of this script):
#   * The script must be DPI aware. An unaware script gets VIRTUALIZED logical
#     pixels from GetWindowRect/GetClientRect, while PrintWindow renders PHYSICAL
#     pixels, so the two would not share a coordinate space.
#   * List-view messages that take a pointer (LVM_SETITEMSTATE, LVM_GETITEMRECT)
#     are not marshalled across processes, so the buffer must live in the target
#     process (VirtualAllocEx + WriteProcessMemory).
#
# Usage:
#   pwsh -File tools\m4-ui-verify.ps1
# Exit code: 0 = all checks passed, 1 = a check failed, 2 = blocked (app did not start).
param(
  [string]$Exe = 'F:\soft\00selfmade\fluxphrase\build\Release\FluxPhrase.exe',
  [string]$OutDir = 'F:\soft\00selfmade\fluxphrase\reports\m4'
)
$ErrorActionPreference = 'Stop'

Add-Type -AssemblyName System.Drawing
Add-Type @'
using System;
using System.Text;
using System.Runtime.InteropServices;
public static class FP {
  public delegate bool EnumProc(IntPtr h, IntPtr p);
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern IntPtr FindWindowW(string c, string w);
  [DllImport("user32.dll")] public static extern bool EnumChildWindows(IntPtr h, EnumProc cb, IntPtr p);
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetClassNameW(IntPtr h, StringBuilder s, int n);
  [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
  [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h, out RECT r);
  [DllImport("user32.dll")] public static extern bool ClientToScreen(IntPtr h, ref POINT p);
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern IntPtr SendMessageW(IntPtr h, uint m, IntPtr w, IntPtr l);
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern IntPtr SendMessageW(IntPtr h, uint m, IntPtr w, string l);
  [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr dc, uint f);
  [DllImport("user32.dll")] public static extern bool RedrawWindow(IntPtr h, IntPtr rc, IntPtr rg, uint f);
  [DllImport("user32.dll")] public static extern bool UpdateWindow(IntPtr h);
  [DllImport("user32.dll")] public static extern bool SetProcessDpiAwarenessContext(IntPtr ctx);
  [DllImport("user32.dll")] public static extern uint GetDpiForWindow(IntPtr h);
  [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
  [DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr h, int n);
  [DllImport("user32.dll")] public static extern IntPtr SetFocus(IntPtr h);
  [DllImport("user32.dll")] public static extern bool AttachThreadInput(uint a, uint b, bool attach);
  [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
  [DllImport("kernel32.dll")] public static extern uint GetCurrentThreadId();
  [DllImport("kernel32.dll")] public static extern IntPtr OpenProcess(uint access, bool inherit, uint pid);
  [DllImport("kernel32.dll")] public static extern bool CloseHandle(IntPtr h);
  [DllImport("kernel32.dll")] public static extern IntPtr VirtualAllocEx(IntPtr proc, IntPtr addr, UIntPtr size, uint type, uint protect);
  [DllImport("kernel32.dll")] public static extern bool VirtualFreeEx(IntPtr proc, IntPtr addr, UIntPtr size, uint type);
  [DllImport("kernel32.dll")] public static extern bool WriteProcessMemory(IntPtr proc, IntPtr addr, byte[] buf, UIntPtr size, out UIntPtr written);
  [DllImport("kernel32.dll")] public static extern bool ReadProcessMemory(IntPtr proc, IntPtr addr, byte[] buf, UIntPtr size, out UIntPtr read);
  [StructLayout(LayoutKind.Sequential)] public struct RECT { public int Left, Top, Right, Bottom; }
  [StructLayout(LayoutKind.Sequential)] public struct POINT { public int X, Y; }
  [StructLayout(LayoutKind.Sequential)]
  public struct LVITEM {
    public uint mask; public int iItem; public int iSubItem; public uint state; public uint stateMask;
    public IntPtr pszText; public int cchTextMax; public int iImage; public IntPtr lParam;
    public int iIndent; public int iGroupId; public uint cColumns; public IntPtr puColumns;
  }
}
'@

# DPI awareness first: it must be set before any window/graphics work so that all
# measurements share one coordinate space.
$script:Aware = [FP]::SetProcessDpiAwarenessContext([IntPtr](-4))
if (-not $script:Aware) { Write-Host "WARN  SetProcessDpiAwarenessContext failed; falling back to manual scaling" }

$WM_SETTEXT       = 0x000C
$EM_SETRECT       = 0x00B3
$EM_GETRECT       = 0x00B2
$LVM_SETITEMSTATE = 0x102B
$LVM_GETITEMRECT  = 0x100E
$LVM_GETITEMCOUNT = 0x1004
$LVIF_STATE       = 0x0008
$RDW_INVALIDATE   = 0x0001
$RDW_UPDATENOW    = 0x0100
$RDW_ALLCHILDREN  = 0x0080
$PROCESS_VM_OPERATION   = 0x0008
$PROCESS_VM_READ        = 0x0010
$PROCESS_VM_WRITE       = 0x0020
$PROCESS_QUERY_INFORMATION = 0x0400

$results = New-Object System.Collections.Generic.List[string]
$failures = 0
function Say([string]$line) {
  Write-Host $line
  $results.Add($line)
}
function Check([string]$name, [bool]$ok, [string]$detail) {
  if ($ok) { Say ("PASS  {0}  {1}" -f $name, $detail) }
  else { Say ("FAIL  {0}  {1}" -f $name, $detail); $script:failures++ }
}

function Get-ClassOf([IntPtr]$h) {
  $sb = New-Object System.Text.StringBuilder 256
  [void][FP]::GetClassNameW($h, $sb, 256)
  return $sb.ToString()
}
function Find-ChildrenByClass([IntPtr]$parent, [string]$cls) {
  $found = New-Object System.Collections.Generic.List[IntPtr]
  $cb = [FP+EnumProc]{
    param($h, $p)
    if ((Get-ClassOf $h) -eq $cls) { $found.Add($h) }
    return $true
  }
  [void][FP]::EnumChildWindows($parent, $cb, [IntPtr]::Zero)
  return $found
}
function Get-Scale([IntPtr]$h) {
  $d = [FP]::GetDpiForWindow($h)
  if ($d -le 0) { $d = 96 }
  return $d / 96.0
}
function Scale-Px([double]$logical, [double]$scale) { return $logical * $scale }
# Window rect in physical pixels.
function Get-Rect([IntPtr]$h) {
  $r = New-Object FP+RECT
  [void][FP]::GetWindowRect($h, [ref]$r)
  if (-not $script:Aware) {
    $s = Get-Scale $h
    $r.Left = [int]($r.Left * $s); $r.Top = [int]($r.Top * $s)
    $r.Right = [int]($r.Right * $s); $r.Bottom = [int]($r.Bottom * $s)
  }
  return $r
}
# Client size in physical pixels.
function Get-ClientSize([IntPtr]$h) {
  $r = New-Object FP+RECT
  [void][FP]::GetClientRect($h, [ref]$r)
  $w = $r.Right - $r.Left
  $ht = $r.Bottom - $r.Top
  if (-not $script:Aware) {
    $s = Get-Scale $h
    $w = [int]($w * $s); $ht = [int]($ht * $s)
  }
  return @($w, $ht)
}
# Offset of the client area inside the window (physical pixels).
function Get-ClientOriginOffset([IntPtr]$h) {
  $p = New-Object FP+POINT
  [void][FP]::ClientToScreen($h, [ref]$p)
  $r = Get-Rect $h
  $dx = $p.X - $r.Left
  $dy = $p.Y - $r.Top
  if (-not $script:Aware) {
    $s = Get-Scale $h
    $dx = [int]($dx * $s); $dy = [int]($dy * $s)
  }
  return @($dx, $dy)
}

# Capture a window into a bitmap (PrintWindow, so no screen scraping needed).
function Capture-Window([IntPtr]$h) {
  $r = Get-Rect $h
  $w = $r.Right - $r.Left
  $ht = $r.Bottom - $r.Top
  if ($w -le 0 -or $ht -le 0) { return $null }
  $bmp = New-Object System.Drawing.Bitmap($w, $ht)
  $g = [System.Drawing.Graphics]::FromImage($bmp)
  $g.Clear([System.Drawing.Color]::White)
  $hdc = $g.GetHdc()
  $ok = [FP]::PrintWindow($h, $hdc, 2)
  $g.ReleaseHdc($hdc)
  $g.Dispose()
  return $bmp
}
function Get-ColorCount([System.Drawing.Bitmap]$bmp, [int]$x0, [int]$y0, [int]$w, [int]$h, [int]$r, [int]$g, [int]$b) {
  $n = 0
  for ($y = $y0; $y -lt ($y0 + $h); $y++) {
    for ($x = $x0; $x -lt ($x0 + $w); $x++) {
      $c = $bmp.GetPixel($x, $y)
      if ([Math]::Abs($c.R - $r) -le 2 -and [Math]::Abs($c.G - $g) -le 2 -and [Math]::Abs($c.B - $b) -le 2) { $n++ }
    }
  }
  return $n
}
# Ink = pixels whose darkest channel is darker than 95.
# Text is 29,29,31; the gray magnifier glyph is 110,110,115 and stays above the threshold.
function Get-InkBox([System.Drawing.Bitmap]$bmp, [int]$x0, [int]$y0, [int]$w, [int]$h) {
  $minX = -1; $minY = -1; $maxX = -1; $maxY = -1; $count = 0
  for ($y = $y0; $y -lt ($y0 + $h); $y++) {
    for ($x = $x0; $x -lt ($x0 + $w); $x++) {
      $c = $bmp.GetPixel($x, $y)
      $darkest = [Math]::Min($c.R, [Math]::Min($c.G, $c.B))
      if ($darkest -lt 95) {
        if ($minX -lt 0 -or $x -lt $minX) { $minX = $x }
        if ($maxX -lt $x) { $maxX = $x }
        if ($minY -lt 0 -or $y -lt $minY) { $minY = $y }
        if ($maxY -lt $y) { $maxY = $y }
        $count++
      }
    }
  }
  return [pscustomobject]@{ Left = $minX; Top = $minY; Right = $maxX; Bottom = $maxY; Count = $count }
}

# Formatting rectangle helpers (EM_SETRECT / EM_GETRECT).
function Get-FormatRect([IntPtr]$h) {
  $m = [System.Runtime.InteropServices.Marshal]::AllocHGlobal(16)
  [void][FP]::SendMessageW($h, $EM_GETRECT, [IntPtr]::Zero, $m)
  $r = [System.Runtime.InteropServices.Marshal]::PtrToStructure($m, [type][FP+RECT])
  [System.Runtime.InteropServices.Marshal]::FreeHGlobal($m)
  return $r
}
function Set-FormatRect([IntPtr]$h, [int]$l, [int]$t, [int]$r, [int]$b) {
  $rect = New-Object FP+RECT
  $rect.Left = $l; $rect.Top = $t; $rect.Right = $r; $rect.Bottom = $b
  $m = [System.Runtime.InteropServices.Marshal]::AllocHGlobal(16)
  [System.Runtime.InteropServices.Marshal]::StructureToPtr($rect, $m, $false)
  # wParam 0 = absolute coordinates (edit controls ignore wParam; rich edit 2.0+ needs 0).
  [void][FP]::SendMessageW($h, $EM_SETRECT, [IntPtr]::Zero, $m)
  [System.Runtime.InteropServices.Marshal]::FreeHGlobal($m)
}
function Measure-Search([IntPtr]$h) {
  Start-Sleep -Milliseconds 150
  [void][FP]::RedrawWindow($h, [IntPtr]::Zero, [IntPtr]::Zero, ($RDW_INVALIDATE -bor $RDW_UPDATENOW))
  Start-Sleep -Milliseconds 200
  $bmp = Capture-Window $h
  if ($null -eq $bmp) { return $null }
  $ink = Get-InkBox $bmp 0 0 $bmp.Width $bmp.Height
  $bmp.Dispose()
  return $ink
}

# ---------- fixture data dir (real app format: version/categories/phrases) ----------
$tmp = Join-Path ([IO.Path]::GetTempPath()) ("fluxphrase-m4-ui-" + [Guid]::NewGuid().ToString('N').Substring(0, 8))
New-Item -ItemType Directory -Path $tmp -Force | Out-Null
$phrases = @(
  "version: 1",
  "next_id: 4",
  "categories:",
  "  - id: 1",
  "    name: `"Greeting`"",
  "    parent_id: 0",
  "    sort: 0",
  "phrases:",
  "  - id: 1",
  "    content: `"Hello there`"",
  "    category_id: 1",
  "    sort: 0",
  "  - id: 2",
  "    content: `"Good morning`"",
  "    category_id: 1",
  "    sort: 1",
  "  - id: 3",
  "    content: `"Acknowledged`"",
  "    category_id: 0",
  "    sort: 2"
) -join "`n"
[IO.File]::WriteAllText((Join-Path $tmp 'phrases.yaml'), $phrases, (New-Object Text.UTF8Encoding($false)))

if (-not (Test-Path $Exe)) { Say ("BLOCKED: exe not found: {0}" -f $Exe); exit 2 }

$proc = Start-Process -FilePath $Exe -ArgumentList @('--data-dir', $tmp) -PassThru
$main = [IntPtr]::Zero
for ($i = 0; $i -lt 60; $i++) {
  Start-Sleep -Milliseconds 250
  $proc.Refresh()
  # NOTE: FindWindowW('FluxPhraseManagerWindow', null) returns 0 on this build even
  # though EnumWindows lists the window as visible, so locate it via the process
  # main window handle instead.
  $main = [IntPtr]$proc.MainWindowHandle
  if ($main -ne [IntPtr]::Zero) { break }
}
if ($main -eq [IntPtr]::Zero) {
  Say ("BLOCKED: manager window not found (alive={0})" -f (-not $proc.HasExited))
  try { $proc | Stop-Process -Force } catch {}
  exit 2
}
[void][FP]::ShowWindow($main, 5)   # SW_SHOW
[void][FP]::SetForegroundWindow($main)
Start-Sleep -Milliseconds 300
Say ("app window hwnd=0x{0:X} class={1}" -f $main.ToInt64(), (Get-ClassOf $main))

$edits = Find-ChildrenByClass $main 'Edit'
$lists = Find-ChildrenByClass $main 'SysListView32'
if ($edits.Count -eq 0) { Say "BLOCKED: search EDIT not found"; try { $proc | Stop-Process -Force } catch {}; exit 2 }
if ($lists.Count -eq 0) { Say "BLOCKED: list view not found"; try { $proc | Stop-Process -Force } catch {}; exit 2 }
$edit = $edits[0]
$list = $lists[0]
Say ("search edit hwnd=0x{0:X}  list hwnd=0x{1:X}" -f $edit.ToInt64(), $list.ToInt64())

$scale = Get-Scale $edit
$tolC1 = Scale-Px 3.0 $scale          # vertical tolerance, logical px
$marginReq = Scale-Px 30.0 $scale     # required left margin, logical px
Say ("INFO  dpi scale = {0:N3} (tolerance {1:N1}px, margin {2:N1}px, physical)" -f $scale, $tolC1, $marginReq)

# ---------- GOOD sample: search box ----------
[void][FP]::SendMessageW($edit, $WM_SETTEXT, [IntPtr]::Zero, 'MMMM')
Start-Sleep -Milliseconds 250

$cs = Get-ClientSize $edit
$clientW = $cs[0]
$clientH = $cs[1]
$off = Get-ClientOriginOffset $edit
$appRect = Get-FormatRect $edit
Say ("INFO  edit client={0}x{1} app formatting rect=({2},{3})-({4},{5})" -f `
    $clientW, $clientH, $appRect.Left, $appRect.Top, $appRect.Right, $appRect.Bottom)

$ink = Measure-Search $edit
if ($null -eq $ink -or $ink.Count -le 0) {
  Check 'C0-search-ink' $false "no ink found in the search box (capture failed?)"
} else {
  $inkLeft = $ink.Left - $off[0]
  $inkCenterY = (($ink.Top + $ink.Bottom) / 2.0) - $off[1]
  $ctrlCenterY = $clientH / 2.0
  $dv = [Math]::Abs($inkCenterY - $ctrlCenterY)
  Say ("INFO  ink=({0},{1})-({2},{3}) inkLeft={4} inkCenterY={5:N1} ctrlCenterY={6:N1} delta={7:N1}" -f `
      $ink.Left, $ink.Top, $ink.Right, $ink.Bottom, $inkLeft, $inkCenterY, $ctrlCenterY, $dv)
  Check 'C1-vertical-center' ($dv -le $tolC1) ("delta={0:N1}px (tolerance {1:N1})" -f $dv, $tolC1)
  Check 'C2-left-margin' ($inkLeft -ge $marginReq) ("ink left = {0}px (need >= {1:N1})" -f $inkLeft, $marginReq)
}

# ---------- NEGATIVE control 1: push the formatting rect to the bottom ----------
$lineH = $appRect.Bottom - $appRect.Top
if ($lineH -le 0) { $lineH = [int](16 * $scale) }
Say ("INFO  negative control: EM_SETRECT top = client height - line height ({0})" -f ($clientH - $lineH))
Set-FormatRect $edit $appRect.Left ($clientH - $lineH) $appRect.Right $clientH
$inkNc = Measure-Search $edit
if ($null -ne $inkNc -and $inkNc.Count -gt 0) {
  $inkCenterNc = (($inkNc.Top + $inkNc.Bottom) / 2.0) - $off[1]
  $dvNc = [Math]::Abs($inkCenterNc - ($clientH / 2.0))
  Say ("INFO  NC1 ink center Y = {0:N1} (control center {1:N1}) delta={2:N1}" -f $inkCenterNc, ($clientH / 2.0), $dvNc)
  Check 'NC1-vertical-criterion-discriminates' ($dvNc -gt $tolC1 * 1.5) ("delta={0:N1}px must exceed {1:N1} on the broken state" -f $dvNc, ($tolC1 * 1.5))
} else {
  Check 'NC1-vertical-criterion-discriminates' $false "no ink in the negative control state"
}
Set-FormatRect $edit $appRect.Left $appRect.Top $appRect.Right $appRect.Bottom
$inkBack = Measure-Search $edit
if ($null -ne $inkBack -and $inkBack.Count -gt 0) {
  $dvBack = [Math]::Abs((($inkBack.Top + $inkBack.Bottom) / 2.0) - $off[1] - ($clientH / 2.0))
  Say ("INFO  after restore: delta={0:N1}" -f $dvBack)
  Check 'NC1b-restore-returns-to-green' ($dvBack -le $tolC1) ("delta={0:N1}px (tolerance {1:N1})" -f $dvBack, $tolC1)
} else {
  Check 'NC1b-restore-returns-to-green' $false "no ink after restoring the app rect"
}

# ---------- NEGATIVE control 2: drop the left margin ----------
Say "INFO  negative control: EM_SETRECT left edge moved to 0"
Set-FormatRect $edit 0 $appRect.Top $appRect.Right $appRect.Bottom
$inkNc2 = Measure-Search $edit
if ($null -ne $inkNc2 -and $inkNc2.Count -gt 0) {
  $inkLeftNc = $inkNc2.Left - $off[0]
  Say ("INFO  NC2 ink left now = {0}px" -f $inkLeftNc)
  Check 'NC2-left-criterion-discriminates' ($inkLeftNc -lt $marginReq) ("ink left = {0}px must be < {1:N1} on the broken state" -f $inkLeftNc, $marginReq)
} else {
  Check 'NC2-left-criterion-discriminates' $false "no ink in the negative control state"
}
Set-FormatRect $edit $appRect.Left $appRect.Top $appRect.Right $appRect.Bottom
$inkBack2 = Measure-Search $edit
if ($null -ne $inkBack2 -and $inkBack2.Count -gt 0) {
  $leftBack = $inkBack2.Left - $off[0]
  Say ("INFO  after restore: ink left = {0}px" -f $leftBack)
  Check 'NC2b-restore-keeps-left-margin' ($leftBack -ge $marginReq) ("ink left = {0}px (need >= {1:N1})" -f $leftBack, $marginReq)
} else {
  Check 'NC2b-restore-keeps-left-margin' $false "no ink after restoring the app rect"
}

# ---------- C3: selected row highlight (cross-process list control) ----------
[void][FP]::SendMessageW($edit, $WM_SETTEXT, [IntPtr]::Zero, '')
Start-Sleep -Milliseconds 300

$appPid = [uint32]0
$appThread = [FP]::GetWindowThreadProcessId($main, [ref]$appPid)
$curThread = [FP]::GetCurrentThreadId()
[void][FP]::AttachThreadInput($curThread, $appThread, $true)
[void][FP]::SetFocus($list)
[void][FP]::AttachThreadInput($curThread, $appThread, $false)

$access = $PROCESS_VM_OPERATION -bor $PROCESS_VM_READ -bor $PROCESS_VM_WRITE -bor $PROCESS_QUERY_INFORMATION
$hProc = [FP]::OpenProcess($access, $false, $appPid)
$remote = [IntPtr]::Zero
if ($hProc -eq [IntPtr]::Zero) {
  Check 'C3-row-highlight' $false ("cannot open app process {0} for cross-process list control access" -f $appPid)
} else {
  $remote = [FP]::VirtualAllocEx($hProc, [IntPtr]::Zero, [UIntPtr]256, 0x3000, 0x04)
  if ($remote -eq [IntPtr]::Zero) {
    Check 'C3-row-highlight' $false "VirtualAllocEx failed in the app process"
  } else {
    # The LVITEM buffer must live in the target process: WM_USER messages are not
    # marshalled, so a pointer from this process would be invalid there.
    function Set-RemoteSelection([IntPtr]$listH, [int]$index) {
      $item = New-Object FP+LVITEM
      $item.mask = $LVIF_STATE
      $item.stateMask = 0x0003   # LVIS_SELECTED | LVIS_FOCUSED
      $item.state = 0x0003
      $size = [System.Runtime.InteropServices.Marshal]::SizeOf($item)
      $mem = [System.Runtime.InteropServices.Marshal]::AllocHGlobal($size)
      [System.Runtime.InteropServices.Marshal]::StructureToPtr($item, $mem, $false)
      $bytes = New-Object byte[] $size
      [System.Runtime.InteropServices.Marshal]::Copy($mem, $bytes, 0, $size)
      [System.Runtime.InteropServices.Marshal]::FreeHGlobal($mem)
      $written = [UIntPtr]::Zero
      [void][FP]::WriteProcessMemory($hProc, $remote, $bytes, [UIntPtr]$size, [ref]$written)
      [void][FP]::SendMessageW($listH, $LVM_SETITEMSTATE, [IntPtr]$index, $remote)
    }
    function Get-RemoteItemRect([IntPtr]$listH, [int]$index) {
      $rect = New-Object FP+RECT
      $rect.Top = 0   # LVIR_BOUNDS
      $size = 16
      $bytes = New-Object byte[] $size
      $written = [UIntPtr]::Zero
      [void][FP]::WriteProcessMemory($hProc, $remote, $bytes, [UIntPtr]$size, [ref]$written)
      [void][FP]::SendMessageW($listH, $LVM_GETITEMRECT, [IntPtr]$index, $remote)
      $got = [UIntPtr]::Zero
      [void][FP]::ReadProcessMemory($hProc, $remote, $bytes, [UIntPtr]$size, [ref]$got)
      $mem = [System.Runtime.InteropServices.Marshal]::AllocHGlobal($size)
      [System.Runtime.InteropServices.Marshal]::Copy($bytes, 0, $mem, $size)
      $out = [System.Runtime.InteropServices.Marshal]::PtrToStructure($mem, [type][FP+RECT])
      [System.Runtime.InteropServices.Marshal]::FreeHGlobal($mem)
      return $out
    }

    $itemCount = [int][FP]::SendMessageW($list, $LVM_GETITEMCOUNT, [IntPtr]::Zero, [IntPtr]::Zero)
    Say ("INFO  list item count = {0}" -f $itemCount)
    $listOff = Get-ClientOriginOffset $list
    function Measure-Row([IntPtr]$listH, [int]$index) {
      Set-RemoteSelection $listH $index
      [void][FP]::RedrawWindow($listH, [IntPtr]::Zero, [IntPtr]::Zero, ($RDW_INVALIDATE -bor $RDW_UPDATENOW -bor $RDW_ALLCHILDREN))
      [void][FP]::UpdateWindow($listH)
      Start-Sleep -Milliseconds 250
      $bmp = Capture-Window $listH
      if ($null -eq $bmp) { return $null }
      $r = Get-RemoteItemRect $listH $index
      $x = $r.Left + $listOff[0]
      $y = $r.Top + $listOff[1]
      $w = $r.Right - $r.Left
      $h = $r.Bottom - $r.Top
      if ($w -le 0 -or $h -le 0) { $bmp.Dispose(); return $null }
      $hit = Get-ColorCount $bmp $x $y $w $h 230 240 254
      $bmp.Dispose()
      return [pscustomobject]@{ X = $x; Y = $y; W = $w; H = $h; Hit = $hit; Total = ($w * $h); Ratio = $hit / [double]($w * $h) }
    }
    function Measure-RowRect([IntPtr]$listH, [int]$index) {
      $bmp = Capture-Window $listH
      if ($null -eq $bmp) { return $null }
      $r = Get-RemoteItemRect $listH $index
      $x = $r.Left + $listOff[0]
      $y = $r.Top + $listOff[1]
      $w = $r.Right - $r.Left
      $h = $r.Bottom - $r.Top
      if ($w -le 0 -or $h -le 0) { $bmp.Dispose(); return $null }
      $hit = Get-ColorCount $bmp $x $y $w $h 230 240 254
      $bmp.Dispose()
      return [pscustomobject]@{ X = $x; Y = $y; W = $w; H = $h; Hit = $hit; Total = ($w * $h); Ratio = $hit / [double]($w * $h) }
    }

    if ($itemCount -lt 2) {
      Check 'C3-row-highlight' $false ("need at least 2 items, got {0}" -f $itemCount)
    } else {
      $r0 = Measure-Row $list 0
      if ($null -eq $r0) {
        Check 'C3-row-highlight' $false "could not measure row 0"
      } else {
        Say ("INFO  selected row 0 rect=({0},{1},{2}x{3}) highlight pixels={4}/{5} ratio={6:P1}" -f $r0.X, $r0.Y, $r0.W, $r0.H, $r0.Hit, $r0.Total, $r0.Ratio)
        Check 'C3-row-highlight' ($r0.Ratio -ge 0.30) ("highlight color covers {0:P1} of the selected row" -f $r0.Ratio)
      }
      # Negative control: select another row. The newly selected row must carry the
      # highlight and the previously selected row must lose it.
      $r1 = Measure-Row $list 1
      if ($null -eq $r1) {
        Check 'NC3-highlight-moves-to-new-row' $false "could not measure row 1"
      } else {
        Say ("INFO  after selecting row 1: row1 highlight ratio={0:P1}" -f $r1.Ratio)
        Check 'NC3-highlight-moves-to-new-row' ($r1.Ratio -ge 0.30) ("the newly selected row must carry the highlight ({0:P1})" -f $r1.Ratio)
        $r0b = Measure-RowRect $list 0
        if ($null -ne $r0b) {
          Say ("INFO  unselected row 0 highlight ratio = {0:P1}" -f $r0b.Ratio)
          Check 'NC3b-unselected-row-has-no-highlight' ($r0b.Ratio -lt 0.05) ("unselected row ratio {0:P1} must be < 5%" -f $r0b.Ratio)
        } else {
          Check 'NC3b-unselected-row-has-no-highlight' $false "could not measure row 0 while row 1 is selected"
        }
      }
    }
    [void][FP]::VirtualFreeEx($hProc, $remote, [UIntPtr]256, 0x8000)
  }
  [void][FP]::CloseHandle($hProc)
}

try { $proc | Stop-Process -Force } catch {}

if (-not (Test-Path $OutDir)) { New-Item -ItemType Directory -Path $OutDir -Force | Out-Null }
$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
$log = Join-Path $OutDir ("ui-verify-" + $stamp + ".txt")
[IO.File]::WriteAllLines($log, $results, (New-Object Text.UTF8Encoding($false)))
Write-Host ("report: {0}" -f $log)
if ($failures -gt 0) { Say ("FAILED checks: {0}" -f $failures); exit 1 }
Say "ALL CHECKS PASSED"
exit 0
