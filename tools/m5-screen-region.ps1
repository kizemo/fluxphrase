# m5-screen-region.ps1
# 屏幕区域像素取证：抓指定矩形的平均亮度/最暗值，用于判断「界面关闭后阴影是否仍留在屏幕上」。
# 桌面前置检查：只允许在 Default 桌面抓屏（影刀 RPA 会开虚拟桌面，在那上面抓到的不是真实画面）。
#
# 用法：
#   pwsh -NoProfile -File tools\m5-screen-region.ps1 -Rect "x,y,w,h" [-Rect "..."] [-Label name]
param(
  [Parameter(Mandatory = $true)][string[]]$Rect,
  [string[]]$Label = @(),
  [string]$OutPath = ''
)

$ErrorActionPreference = 'Stop'

Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
public static class ScreenRegion {
  [DllImport("user32.dll")] public static extern IntPtr GetDC(IntPtr h);
  [DllImport("user32.dll")] public static extern int ReleaseDC(IntPtr h, IntPtr dc);
  [DllImport("gdi32.dll")] public static extern IntPtr CreateCompatibleDC(IntPtr dc);
  [DllImport("gdi32.dll")] public static extern IntPtr CreateDIBSection(IntPtr dc, ref BITMAPINFO bi, uint usage, out IntPtr bits, IntPtr hSection, uint offset);
  [DllImport("gdi32.dll")] public static extern IntPtr SelectObject(IntPtr dc, IntPtr obj);
  [DllImport("gdi32.dll")] public static extern bool DeleteObject(IntPtr obj);
  [DllImport("gdi32.dll")] public static extern bool DeleteDC(IntPtr dc);
  [DllImport("gdi32.dll")] public static extern bool BitBlt(IntPtr dst, int x, int y, int w, int h, IntPtr src, int sx, int sy, uint rop);
  [StructLayout(LayoutKind.Sequential)] public struct BITMAPINFOHEADER {
    public int Size; public int Width; public int Height; public short Planes; public short BitCount;
    public int Compression; public int SizeImage; public int XPelsPerMeter; public int YPelsPerMeter;
    public int ClrUsed; public int ClrImportant;
  }
  [StructLayout(LayoutKind.Sequential)] public struct BITMAPINFO {
    public BITMAPINFOHEADER Header; public int Colors0; public int Colors1; public int Colors2;
  }

  // 返回 mean / min / max 灰度；抓不到返回 -1。
  public static double[] Measure(int x, int y, int w, int h) {
    if (w <= 0 || h <= 0) return new double[]{-1,-1,-1};
    IntPtr screen = GetDC(IntPtr.Zero);
    IntPtr mem = CreateCompatibleDC(screen);
    BITMAPINFO bi = new BITMAPINFO();
    bi.Header.Size = Marshal.SizeOf(typeof(BITMAPINFOHEADER));
    bi.Header.Width = w; bi.Header.Height = -h; bi.Header.Planes = 1; bi.Header.BitCount = 32;
    bi.Header.Compression = 0;
    IntPtr bits;
    IntPtr bmp = CreateDIBSection(mem, ref bi, 0, out bits, IntPtr.Zero, 0);
    if (bmp == IntPtr.Zero) { DeleteDC(mem); ReleaseDC(IntPtr.Zero, screen); return new double[]{-1,-1,-1}; }
    IntPtr old = SelectObject(mem, bmp);
    bool ok = BitBlt(mem, 0, 0, w, h, screen, x, y, 0x00CC0020);
    double sum = 0, mn = 255, mx = 0; long n = 0;
    if (ok) {
      int stride = w * 4;
      for (int yy = 0; yy < h; yy++) {
        for (int xx = 0; xx < w; xx++) {
          IntPtr p = IntPtr.Add(bits, yy * stride + xx * 4);
          int b = Marshal.ReadByte(p), g = Marshal.ReadByte(p, 1), r = Marshal.ReadByte(p, 2);
          double l = 0.299 * r + 0.587 * g + 0.114 * b;
          sum += l; n++;
          if (l < mn) mn = l;
          if (l > mx) mx = l;
        }
      }
    }
    SelectObject(mem, old); DeleteObject(bmp); DeleteDC(mem); ReleaseDC(IntPtr.Zero, screen);
    if (n == 0) return new double[]{-1,-1,-1};
    return new double[]{ sum / n, mn, mx };
  }
}
'@

# 桌面名检查：必须在 Default 桌面（影刀会开虚拟桌面，抓到的不是真实画面）
$desktopName = ''
try {
  $src = @'
using System;
using System.Text;
using System.Runtime.InteropServices;
public static class DeskChk {
  [DllImport("user32.dll")] public static extern IntPtr GetThreadDesktop(uint tid);
  [DllImport("user32.dll")] public static extern bool GetUserObjectInformationW(IntPtr h, int idx, StringBuilder buf, int n, out int need);
}
'@
  Add-Type -TypeDefinition $src
  $h = [DeskChk]::GetThreadDesktop([System.Diagnostics.Process]::GetCurrentProcess().Id)
  $sb = New-Object System.Text.StringBuilder 256
  $need = 0
  [void][DeskChk]::GetUserObjectInformationW($h, 2, $sb, 256, [ref]$need)  # UOI_NAME
  $desktopName = $sb.ToString()
} catch {
  $desktopName = "unknown($($_.Exception.Message))"
}

$out = "=== screen region @ $(Get-Date -Format 'MM-dd HH:mm:ss') === desktop=$desktopName"
if ($desktopName -ne 'Default') {
  $out += "`nSKIP: 当前线程不在 Default 桌面（桌面名=$desktopName），抓屏结果不代表真实画面。"
}

for ($i = 0; $i -lt $Rect.Count; $i++) {
  $parts = $Rect[$i] -split ','
  if ($parts.Count -lt 4) { $out += "`nBADRECT $($Rect[$i])"; continue }
  $x = [int]$parts[0]; $y = [int]$parts[1]; $w = [int]$parts[2]; $h = [int]$parts[3]
  $m = [ScreenRegion]::Measure($x, $y, $w, $h)
  $name = if ($i -lt $Label.Count) { $Label[$i] } else { "rect$i" }
  $out += "`n{0,-22} ({1},{2},{3}x{4}) mean={5} min={6} max={7}" -f $name, $x, $y, $w, $h,
    [math]::Round($m[0], 2), [math]::Round($m[1], 2), [math]::Round($m[2], 2)
}

if ($OutPath) {
  $dir = Split-Path -Parent $OutPath
  if ($dir -and -not (Test-Path $dir)) { New-Item -ItemType Directory -Path $dir -Force | Out-Null }
  Set-Content -Path $OutPath -Value $out -Encoding UTF8
}
Write-Output $out
