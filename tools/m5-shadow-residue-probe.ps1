# m5-shadow-residue-probe.ps1
# 阴影残留判据探针（修掉旧探针 m5-shadow-probe.ps1 的判据符号 bug）：
#   旧探针用 (luma_shown - luma_hidden) > 6 判「残留」。但阴影是让区域变暗，
#   真有残留时 delta ≈ 0（甚至为负）⇒ 旧判据方向反了，抓不到残留。
#   新探针改用「卡片边缘阴影最强的一条细带」对比「同尺寸远处壁纸参照」：
#     敏感度检验：wall - luma_edge_shown   > 4   （证明这一带确实测得到阴影）
#     残留判据：wall - luma_edge_hidden   > 4   （隐藏后仍偏暗 ⇒ 残留）
#   同时枚举全部顶层窗口，检查隐藏后是否还有可见阴影带 / DWM SysShadow 窗口。
# 用法：
#   pwsh -NoProfile -File tools\m5-shadow-residue-probe.ps1 -ExePath <exe> [-OutPath xxx.txt]
param(
  [Parameter(Mandatory = $true)][string]$ExePath,
  [string]$OutPath = '',
  [int]$ReadySeconds = 8,
  [int]$AfterHideSeconds = 3
)

$ErrorActionPreference = 'Stop'

Add-Type -TypeDefinition @'
using System;
using System.Text;
using System.Runtime.InteropServices;
public static class ShadowResidue {
  public delegate bool EnumProc(IntPtr hwnd, IntPtr lParam);
  [DllImport("user32.dll")] public static extern bool EnumWindows(EnumProc cb, IntPtr p);
  [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern int GetClassNameW(IntPtr h, StringBuilder sb, int n);
  [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
  [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
  [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
  [DllImport("user32.dll")] public static extern bool PostMessageW(IntPtr h, uint msg, IntPtr wp, IntPtr lp);
  [DllImport("user32.dll")] public static extern int GetSystemMetrics(int i);
  [DllImport("user32.dll")] public static extern IntPtr GetThreadDesktop(uint tid);
  [DllImport("user32.dll")] public static extern bool GetUserObjectInformationW(IntPtr h, int i, StringBuilder p, uint n, out uint len);
  [DllImport("kernel32.dll")] public static extern uint GetCurrentThreadId();
  [DllImport("user32.dll")] public static extern IntPtr GetDC(IntPtr h);
  [DllImport("user32.dll")] public static extern int ReleaseDC(IntPtr h, IntPtr dc);
  [DllImport("gdi32.dll")] public static extern IntPtr CreateCompatibleDC(IntPtr dc);
  [DllImport("gdi32.dll")] public static extern IntPtr CreateDIBSection(IntPtr dc, ref BITMAPINFO bi, uint usage, out IntPtr bits, IntPtr hSection, uint offset);
  [DllImport("gdi32.dll")] public static extern IntPtr SelectObject(IntPtr dc, IntPtr obj);
  [DllImport("gdi32.dll")] public static extern bool DeleteObject(IntPtr obj);
  [DllImport("gdi32.dll")] public static extern bool DeleteDC(IntPtr dc);
  [DllImport("gdi32.dll")] public static extern bool BitBlt(IntPtr dst, int x, int y, int w, int h, IntPtr src, int sx, int sy, uint rop);
  [StructLayout(LayoutKind.Sequential)] public struct RECT { public int Left, Top, Right, Bottom; }
  [StructLayout(LayoutKind.Sequential)] public struct BITMAPINFOHEADER {
    public int Size; public int Width; public int Height; public short Planes; public short BitCount;
    public int Compression; public int SizeImage; public int XPelsPerMeter; public int YPelsPerMeter;
    public int ClrUsed; public int ClrImportant;
  }
  [StructLayout(LayoutKind.Sequential)] public struct BITMAPINFO {
    public BITMAPINFOHEADER Header; public int Colors0; public int Colors1; public int Colors2;
  }

  public static string DesktopName() {
    IntPtr d = GetThreadDesktop(GetCurrentThreadId());
    if (d == IntPtr.Zero) return "(none)";
    StringBuilder sb = new StringBuilder(256);
    uint len = 0;
    if (!GetUserObjectInformationW(d, 2 /*UOI_NAME*/, sb, 256, out len)) return "(unknown)";
    return sb.ToString();
  }

  // 抓屏幕矩形，返回每像素灰度均值（0=黑 255=白）。抓不到返回 -1。
  public static double MeanLuma(int x, int y, int w, int h) {
    if (w <= 0 || h <= 0) return -1;
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (w <= 0 || h <= 0) return -1;
    IntPtr screen = GetDC(IntPtr.Zero);
    IntPtr mem = CreateCompatibleDC(screen);
    BITMAPINFO bi = new BITMAPINFO();
    bi.Header.Size = Marshal.SizeOf(typeof(BITMAPINFOHEADER));
    bi.Header.Width = w; bi.Header.Height = -h; bi.Header.Planes = 1; bi.Header.BitCount = 32;
    bi.Header.Compression = 0;
    IntPtr bits;
    IntPtr bmp = CreateDIBSection(mem, ref bi, 0, out bits, IntPtr.Zero, 0);
    if (bmp == IntPtr.Zero) { DeleteDC(mem); ReleaseDC(IntPtr.Zero, screen); return -1; }
    IntPtr old = SelectObject(mem, bmp);
    // CAPTUREBLT (0x40000000) 必须带上：不带时 GDI 抓屏根本抓不到分层窗口，
    // 阴影带（WS_EX_LAYERED）会被整块漏掉 ⇒ 判据对阴影失明。
    bool ok = BitBlt(mem, 0, 0, w, h, screen, x, y, 0x40CC0020);
    double sum = 0; long n = 0;
    if (ok) {
      int stride = w * 4;
      for (int yy = 0; yy < h; yy++) {
        for (int xx = 0; xx < w; xx++) {
          IntPtr p = IntPtr.Add(bits, yy * stride + xx * 4);
          int b = Marshal.ReadByte(p), g = Marshal.ReadByte(p, 1), r = Marshal.ReadByte(p, 2);
          sum += 0.299 * r + 0.587 * g + 0.114 * b; n++;
        }
      }
    }
    SelectObject(mem, old); DeleteObject(bmp); DeleteDC(mem); ReleaseDC(IntPtr.Zero, screen);
    return n == 0 ? -1 : sum / n;
  }
}
'@

function Get-AllWindows {
  $list = New-Object System.Collections.Generic.List[object]
  $cb = [ShadowResidue+EnumProc]{
    param($h, $l)
    $procId = 0
    [void][ShadowResidue]::GetWindowThreadProcessId($h, [ref]$procId)
    $cn = New-Object System.Text.StringBuilder 256
    [void][ShadowResidue]::GetClassNameW($h, $cn, 256)
    $rc = New-Object ShadowResidue+RECT
    [void][ShadowResidue]::GetWindowRect($h, [ref]$rc)
    $list.Add([PSCustomObject]@{
      Hwnd = $h; Pid = $procId; Class = $cn.ToString(); Visible = [ShadowResidue]::IsWindowVisible($h); Rect = $rc
    })
    return $true
  }
  [void][ShadowResidue]::EnumWindows($cb, [IntPtr]::Zero)
  return $list
}

function Format-Windows($list) {
  if (-not $list -or $list.Count -eq 0) { return '  (none)' }
  $s = ''
  foreach ($w in $list) {
    $s += "`n  {0,-26} vis={1,-6} rect=({2},{3})-({4},{5})" -f $w.Class, $w.Visible,
      $w.Rect.Left, $w.Rect.Top, $w.Rect.Right, $w.Rect.Bottom
  }
  return $s
}

$out = "=== shadow residue probe @ $(Get-Date -Format 'MM-dd HH:mm:ss') ===`nexe=$ExePath`ndesktop=$([ShadowResidue]::DesktopName())"
$proc = $null
try {
  $tag = 'ShadowR' + (Get-Random -Minimum 1000 -Maximum 9999)
  [Environment]::SetEnvironmentVariable('FLUXPHRASE_INSTANCE_NAME', $tag)
  [Environment]::SetEnvironmentVariable('FLUXPHRASE_AUTO_SHOW', '1')
  $fixture = Join-Path $env:TEMP ("fluxphrase-" + $tag)
  New-Item -ItemType Directory -Path $fixture -Force | Out-Null
  $proc = Start-Process -FilePath $ExePath -ArgumentList @('--data-dir', ('"{0}"' -f $fixture)) -PassThru -WorkingDirectory $fixture
  $out += "`ninstance=$tag pid=$($proc.Id) fixture=$fixture"

  Start-Sleep -Seconds $ReadySeconds
  $w1 = Get-AllWindows
  $own = @($w1 | Where-Object { $_.Pid -eq $proc.Id })
  $mgr = $own | Where-Object { $_.Class -eq 'FluxPhraseManagerWindow' } | Select-Object -First 1
  $strips = @($own | Where-Object { $_.Class -eq 'FluxPhraseCardShadow' })
  $out += "`n--- [1] panel shown ---" + (Format-Windows $own)
  if ($mgr -eq $null) { throw 'manager window not found' }
  $card = $mgr.Rect
  $out += "`ncard_rect=($($card.Left),$($card.Top))-($($card.Right),$($card.Bottom))"

  # 采样带：卡片右侧一条（阴影最强处）、卡片下方一条
  $edgeR = @{ x = $card.Right; y = ($card.Top + 40); w = 20; h = 80 }
  $edgeB = @{ x = ($card.Left + 40); y = $card.Bottom; w = 80; h = 20 }
  # 壁纸参照：同形状、离面板 400px 的地方
  $sw = [ShadowResidue]::GetSystemMetrics(0); $sh = [ShadowResidue]::GetSystemMetrics(1)
  $refR = @{ x = ($card.Right + 400); y = ($card.Top + 40); w = 20; h = 80 }
  $refB = @{ x = ($card.Left + 40); y = ($card.Top - 220); w = 80; h = 20 }
  $refOkR = ($refR.x + $refR.w -le $sw) -and ($refR.y + $refR.h -le $sh) -and ($refR.y -ge 0)
  $refOkB = ($refB.x + $refB.w -le $sw) -and ($refB.y + $refB.h -le $sh) -and ($refB.y -ge 0)
  if (-not ($refOkR -and $refOkB)) { $out += "`nWARN: wallpaper reference rect off-screen (screen=${sw}x${sh}) => wall=NA" }

  function GetLuma($r) { return [ShadowResidue]::MeanLuma($r.x, $r.y, $r.w, $r.h) }
  $edgeRShown = GetLuma $edgeR; $edgeBShown = GetLuma $edgeB
  $wallR = if ($refOkR) { GetLuma $refR } else { -1 }
  $wallB = if ($refOkB) { GetLuma $refB } else { -1 }
  $out += "`nedgeR_shown=$edgeRShown edgeB_shown=$edgeBShown wallR=$wallR wallB=$wallB"

  [void][ShadowResidue]::PostMessageW($mgr.Hwnd, 0x0010, [IntPtr]::Zero, [IntPtr]::Zero)
  $out += "`n--- posted WM_CLOSE to manager 0x$('{0:X}' -f $mgr.Hwnd.ToInt64()) ---"
  Start-Sleep -Seconds $AfterHideSeconds

  $w2 = Get-AllWindows
  $own2 = @($w2 | Where-Object { $_.Pid -eq $proc.Id })
  $mgr2 = $own2 | Where-Object { $_.Class -eq 'FluxPhraseManagerWindow' } | Select-Object -First 1
  $strips2 = @($own2 | Where-Object { $_.Class -eq 'FluxPhraseCardShadow' })
  $out += "`n--- [2] after close ---" + (Format-Windows $own2)
  $out += "`nmanager_visible_after_close=" + $(if ($mgr2) { $mgr2.Visible } else { 'n/a' })
  $out += "`nstrips_visible_after_close=" + (($strips2 | Where-Object { $_.Visible }).Count) + "/" + $strips2.Count

  # 还有没有别的可见窗口盖在卡片区域上（例如 DWM 的 SysShadow）
  $overlap = @($w2 | Where-Object {
      $_.Visible -and $_.Rect.Right -gt $card.Left -and $_.Rect.Left -lt $card.Right -and
      $_.Rect.Bottom -gt $card.Top -and $_.Rect.Top -lt $card.Bottom -and
      $_.Hwnd -ne $mgr.Hwnd
    })
  $out += "`nvisible_windows_overlapping_card=" + $overlap.Count
  foreach ($w in $overlap) {
    $out += "`n  overlap {0,-26} pid={1} rect=({2},{3})-({4},{5})" -f $w.Class, $w.Pid, $w.Rect.Left, $w.Rect.Top, $w.Rect.Right, $w.Rect.Bottom
  }

  $edgeRHidden = GetLuma $edgeR; $edgeBHidden = GetLuma $edgeB
  $out += "`nedgeR_hidden=$edgeRHidden edgeB_hidden=$edgeBHidden"

  $verdict = 'CLEAN'
  $sensR = if ($wallR -ge 0 -and $edgeRShown -ge 0) { [math]::Round($wallR - $edgeRShown, 2) } else { 'NA' }
  $sensB = if ($wallB -ge 0 -and $edgeBShown -ge 0) { [math]::Round($wallB - $edgeBShown, 2) } else { 'NA' }
  $resR = if ($wallR -ge 0 -and $edgeRHidden -ge 0) { [math]::Round($wallR - $edgeRHidden, 2) } else { 'NA' }
  $resB = if ($wallB -ge 0 -and $edgeBHidden -ge 0) { [math]::Round($wallB - $edgeBHidden, 2) } else { 'NA' }
  $out += "`nsensitivity_wall_minus_shown: R=$sensR B=$sensB  (需 > 4，说明这一带测得到阴影)"
  $out += "residue_wall_minus_hidden:   R=$resR B=$resB  (需 > 4 ⇒ 隐藏后仍偏暗 = 残留)"

  $shadowOverlap = @($overlap | Where-Object { $_.Class -like '*Shadow*' })
  $out += "`nvisible_shadow_windows_overlapping_card=" + $shadowOverlap.Count
  if (($strips2 | Where-Object { $_.Visible }).Count -gt 0) { $verdict = 'RESIDUE_WINDOW' }
  elseif ($shadowOverlap.Count -gt 0) { $verdict = 'RESIDUE_OVERLAP' }
  elseif (($resR -ne 'NA' -and $resR -gt 4) -or ($resB -ne 'NA' -and $resB -gt 4)) { $verdict = 'RESIDUE_PIXELS' }
  elseif (($sensR -ne 'NA' -and $sensR -le 4) -and ($sensB -ne 'NA' -and $sensB -le 4)) { $verdict = 'INCONCLUSIVE_NOT_SENSITIVE' }
  $out += "`nVERDICT=$verdict"
} catch {
  $out += "`nERROR: $($_.Exception.Message)"
} finally {
  if ($proc -and -not $proc.HasExited) {
    Stop-Process -Id $proc.Id -Force -ErrorAction SilentlyContinue
    $out += "`nprobe process killed (pid $($proc.Id))"
  }
  [Environment]::SetEnvironmentVariable('FLUXPHRASE_INSTANCE_NAME', $null)
  [Environment]::SetEnvironmentVariable('FLUXPHRASE_AUTO_SHOW', $null)
}

if ($OutPath) {
  $dir = Split-Path -Parent $OutPath
  if ($dir -and -not (Test-Path $dir)) { New-Item -ItemType Directory -Path $dir -Force | Out-Null }
  Set-Content -Path $OutPath -Value $out -Encoding UTF8
}
Write-Output $out
