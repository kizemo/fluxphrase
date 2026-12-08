# m5-shadow-shot.ps1
# 阴影「截图法」取证（动态取景版）：
#   1) 面板显示态  2) WM_CLOSE 之后  3) 进程退出之后（桌面基线）
# 取景按面板实际矩形外扩（把右/下两条阴影带一起框进来），并用 SetWindowPos(HWND_TOPMOST)
# 把面板置前，否则面板会被别的窗口压住 ⇒ 截到的不是目标。
param(
  [Parameter(Mandatory = $true)][string]$ExePath,
  [Parameter(Mandatory = $true)][string]$OutDir,
  [int]$ReadySeconds = 8,
  [int]$AfterHideSeconds = 3
)

$ErrorActionPreference = 'Stop'
New-Item -ItemType Directory -Path $OutDir -Force | Out-Null
Add-Type -AssemblyName System.Drawing

Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
public static class Shot {
  [DllImport("user32.dll")] public static extern IntPtr GetDC(IntPtr h);
  [DllImport("user32.dll")] public static extern int ReleaseDC(IntPtr h, IntPtr dc);
  [DllImport("gdi32.dll")] public static extern bool BitBlt(IntPtr dst, int x, int y, int w, int h, IntPtr src, int sx, int sy, uint rop);
  [DllImport("user32.dll")] public static extern bool PostMessageW(IntPtr h, uint msg, IntPtr wp, IntPtr lp);
  [DllImport("user32.dll")] public static extern bool EnumWindows(EnumProc cb, IntPtr p);
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetClassNameW(IntPtr h, System.Text.StringBuilder sb, int n);
  [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
  [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
  [DllImport("user32.dll")] public static extern bool SetWindowPos(IntPtr h, IntPtr after, int x, int y, int w, int h2, uint flags);
  [DllImport("user32.dll")] public static extern int GetSystemMetrics(int i);
  public delegate bool EnumProc(IntPtr h, IntPtr l);
  [StructLayout(LayoutKind.Sequential)] public struct RECT { public int Left, Top, Right, Bottom; }

  public static bool BitBltTo(IntPtr dstHdc, int x, int y, int w, int h, bool captureBlt) {
    IntPtr src = GetDC(IntPtr.Zero);
    uint rop = captureBlt ? 0x40CC0020u : 0x00CC0020u;
    bool ok = BitBlt(dstHdc, 0, 0, w, h, src, x, y, rop);
    ReleaseDC(IntPtr.Zero, src);
    return ok;
  }

  public static void Topmost(IntPtr h, bool on) {
    SetWindowPos(h, on ? new IntPtr(-1) : new IntPtr(-2), 0, 0, 0, 0, 0x0001 | 0x0002 | 0x0040);
  }

  public static IntPtr FindManager(uint target, out RECT rect) {
    IntPtr found = IntPtr.Zero;
    RECT r = new RECT();
    EnumWindows(delegate(IntPtr h, IntPtr l) {
      uint pid; GetWindowThreadProcessId(h, out pid);
      if (pid == target) {
        System.Text.StringBuilder sb = new System.Text.StringBuilder(256);
        GetClassNameW(h, sb, 256);
        if (sb.ToString() == "FluxPhraseManagerWindow") { found = h; GetWindowRect(h, out r); return false; }
      }
      return true;
    }, IntPtr.Zero);
    rect = r;
    return found;
  }
}
'@

$script:sx = 0; $script:sy = 0; $script:sw = 100; $script:sh = 100

function Shot-Save([string]$name, [bool]$captureBlt) {
  $path = Join-Path $OutDir $name
  $bmp = New-Object System.Drawing.Bitmap($script:sw, $script:sh)
  $g = [System.Drawing.Graphics]::FromImage($bmp)
  $hdc = $g.GetHdc()
  $ok = [Shot]::BitBltTo($hdc, $script:sx, $script:sy, $script:sw, $script:sh, $captureBlt)
  $g.ReleaseHdc($hdc)
  $g.Dispose()
  $bmp.Save($path, [System.Drawing.Imaging.ImageFormat]::Png)
  $bmp.Dispose()
  "shot $name region=($script:sx,$script:sy)-$($script:sx + $script:sw),$($script:sy + $script:sh) captureBlt=$captureBlt blt_ok=$ok bytes=$((Get-Item $path).Length)"
}

$proc = $null
try {
  $tag = 'ShadowS' + (Get-Random -Minimum 1000 -Maximum 9999)
  [Environment]::SetEnvironmentVariable('FLUXPHRASE_INSTANCE_NAME', $tag)
  [Environment]::SetEnvironmentVariable('FLUXPHRASE_AUTO_SHOW', '1')
  $fixture = Join-Path $env:TEMP ("fluxphrase-" + $tag)
  New-Item -ItemType Directory -Path $fixture -Force | Out-Null
  $proc = Start-Process -FilePath $ExePath -ArgumentList @('--data-dir', ('"{0}"' -f $fixture)) -PassThru -WorkingDirectory $fixture
  "instance=$tag pid=$($proc.Id)"
  Start-Sleep -Seconds $ReadySeconds

  $rc = New-Object Shot+RECT
  $h = [Shot]::FindManager([uint32]$proc.Id, [ref]$rc)
  "manager_hwnd=0x$('{0:X}' -f $h.ToInt64()) rect=($($rc.Left),$($rc.Top))-($($rc.Right),$($rc.Bottom))"
  if ($h -eq [IntPtr]::Zero) { throw 'manager window not found' }
  [Shot]::Topmost($h, $true)
  Start-Sleep -Milliseconds 900

  $smw = [Shot]::GetSystemMetrics(0); $smh = [Shot]::GetSystemMetrics(1)
  $script:sx = [math]::Max(0, $rc.Left - 140)
  $script:sy = [math]::Max(0, $rc.Top - 60)
  $script:sw = [math]::Min($smw - $script:sx, ($rc.Right - $rc.Left) + 320)
  $script:sh = [math]::Min($smh - $script:sy, ($rc.Bottom - $rc.Top) + 260)
  Shot-Save '1-shown.png' $true

  [void][Shot]::PostMessageW($h, 0x0010, [IntPtr]::Zero, [IntPtr]::Zero)
  Start-Sleep -Seconds $AfterHideSeconds
  Shot-Save '2-after-close.png' $true

  Stop-Process -Id $proc.Id -Force -ErrorAction SilentlyContinue
  Start-Sleep -Seconds 2
  Shot-Save '3-after-kill.png' $true
} finally {
  if ($proc -and -not $proc.HasExited) { Stop-Process -Id $proc.Id -Force -ErrorAction SilentlyContinue }
  [Environment]::SetEnvironmentVariable('FLUXPHRASE_INSTANCE_NAME', $null)
  [Environment]::SetEnvironmentVariable('FLUXPHRASE_AUTO_SHOW', $null)
}
