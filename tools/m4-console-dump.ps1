# M4 console screen dump helper for FluxPhrase (ASCII only).
#
# Attaches to another process console and reads its visible screen buffer, so a
# console target can be verified by reading the text back instead of by eye.
#
# Two Win32 details this helper has to get right:
#   1. The helper is spawned with CREATE_NO_WINDOW, so it INHERITS the parent
#      console. AttachConsole fails with ERROR_ACCESS_DENIED while a console is
#      still attached, so FreeConsole() has to run first.
#   2. After AttachConsole the standard handles are not usable; opening
#      "CONOUT$" is the reliable way to get the attached console screen buffer.
param(
  [int]$TargetPid,
  [string]$OutFile
)
$ErrorActionPreference = 'Continue'

Add-Type @'
using System;
using System.Text;
using System.Runtime.InteropServices;
public static class MC {
  [StructLayout(LayoutKind.Sequential)] public struct COORD { public short X; public short Y; }
  [StructLayout(LayoutKind.Sequential)] public struct SMALL_RECT { public short Left; public short Top; public short Right; public short Bottom; }
  [StructLayout(LayoutKind.Sequential)]
  public struct CSBI {
    public COORD dwSize; public COORD dwCursorPosition; public short wAttributes;
    public SMALL_RECT srWindow; public COORD dwMaximumWindowSize;
  }
  [DllImport("kernel32.dll", SetLastError=true)] public static extern bool AttachConsole(uint pid);
  [DllImport("kernel32.dll", SetLastError=true)] public static extern bool FreeConsole();
  [DllImport("kernel32.dll")] public static extern IntPtr GetStdHandle(int n);
  [DllImport("kernel32.dll", SetLastError=true, CharSet=CharSet.Unicode)]
  public static extern IntPtr CreateFileW(string name, uint access, uint share, IntPtr sec, uint creation, uint flags, IntPtr tmpl);
  [DllImport("kernel32.dll")] public static extern bool CloseHandle(IntPtr h);
  [DllImport("kernel32.dll")] public static extern bool GetConsoleScreenBufferInfo(IntPtr h, out CSBI info);
  [DllImport("kernel32.dll", CharSet=CharSet.Unicode)]
  public static extern bool ReadConsoleOutputCharacterW(IntPtr h, StringBuilder buf, uint len, COORD coord, out uint read);
}
'@

$text = ''
$diag = New-Object System.Collections.Generic.List[string]

# Detach from the inherited console first, otherwise AttachConsole is denied.
[void][MC]::FreeConsole()
$attached = [MC]::AttachConsole([uint32]$TargetPid)
$diag.Add("attached=" + $attached + " err=" + [Runtime.InteropServices.Marshal]::GetLastWin32Error())
if ($attached) {
  $handle = [MC]::CreateFileW('CONOUT$', 0xC0000000, 0x00000003, [IntPtr]::Zero, 3, 0, [IntPtr]::Zero)
  $diag.Add("conoutHandle=" + $handle + " err=" + [Runtime.InteropServices.Marshal]::GetLastWin32Error())
  if ($handle -eq [IntPtr]::Zero -or $handle -eq [IntPtr](-1)) {
    $handle = [MC]::GetStdHandle(-11)
    $diag.Add("fallbackStdOut=" + $handle)
  }
  $info = New-Object MC+CSBI
  $okInfo = [MC]::GetConsoleScreenBufferInfo($handle, [ref]$info)
  $diag.Add("screenBufferInfo=" + $okInfo + " size=" + $info.dwSize.X + "x" + $info.dwSize.Y +
            " window=(" + $info.srWindow.Left + "," + $info.srWindow.Top + ")-(" +
            $info.srWindow.Right + "," + $info.srWindow.Bottom + ")")
  if ($okInfo) {
    $width = $info.srWindow.Right - $info.srWindow.Left + 1
    $rows = New-Object System.Collections.Generic.List[string]
    for ($y = $info.srWindow.Top; $y -le $info.srWindow.Bottom; $y++) {
      $coord = New-Object MC+COORD
      $coord.X = $info.srWindow.Left
      $coord.Y = $y
      $sb = New-Object System.Text.StringBuilder $width
      $read = [uint32]0
      [void][MC]::ReadConsoleOutputCharacterW($handle, $sb, [uint32]$width, $coord, [ref]$read)
      $rows.Add($sb.ToString())
    }
    $text = ($rows -join "`n")
    $diag.Add("rows=" + $rows.Count + " textLen=" + $text.Length)
    $diag.Add("firstChars=" + ($text.Substring(0, [Math]::Min(300, $text.Length)) -replace "[`r`n]", "|"))
  }
  [void][MC]::CloseHandle($handle)
  [void][MC]::FreeConsole()
}
if (-not [string]::IsNullOrEmpty($OutFile)) {
  [IO.File]::WriteAllText($OutFile + '.diag', ($diag -join "`n"), (New-Object Text.UTF8Encoding($false)))
}

if ([string]::IsNullOrEmpty($OutFile)) { Write-Output $text; exit 0 }
[IO.File]::WriteAllText($OutFile, $text, (New-Object Text.UTF8Encoding($false)))
exit 0
