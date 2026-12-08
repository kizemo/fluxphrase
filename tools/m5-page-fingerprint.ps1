#requires -Version 7
<#
  m5-page-fingerprint.ps1 -- read the first bytes of every fully-resident
  unnamed MEM_MAPPED section view in a process, so we can tell what it is:
  pixel surface / font blob / UTF-16 text / plain arena.

  Why: the M5 growth step is one new pagefile-backed section view per panel
  show, fully resident (4.207 MB). Its name is empty, so the only remaining
  discriminator is content.

  Usage:
    pwsh -NoProfile -File tools\m5-page-fingerprint.ps1 -ProcessId 1234 -OutPath reports\m5\fp.txt
#>
[CmdletBinding()]
param(
  [Parameter(Mandatory = $true)][int]$ProcessId,
  [double]$MinResidentMB = 1.0,
  [double]$MaxSizeMB = 64.0,
  [double]$MinSizeMB = 0.5,
  [string]$OutPath = ''
)

$ErrorActionPreference = 'Stop'

if (-not ('M5PagePrint1' -as [type])) {
  Add-Type -TypeDefinition @'
using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
using System.Text;

public sealed class M5FpRegion {
  public long Base;
  public long Size;
  public long Resident;
  public string Protect = "";
  public byte[] Head = new byte[0];
  public byte[] Mid = new byte[0];
  public byte[] Tail = new byte[0];
}

public static class M5PagePrint1 {
  [StructLayout(LayoutKind.Sequential)]
  public struct MEMORY_BASIC_INFORMATION {
    public IntPtr BaseAddress;
    public IntPtr AllocationBase;
    public uint AllocationProtect;
    public IntPtr RegionSize;
    public uint State;
    public uint Protect;
    public uint Type;
  }

  [StructLayout(LayoutKind.Sequential)]
  public struct PSAPI_WORKING_SET_EX_BLOCK {
    public UIntPtr Flags;
  }
  [StructLayout(LayoutKind.Sequential)]
  public struct PSAPI_WORKING_SET_EX_INFORMATION {
    public IntPtr VirtualAddress;
    public PSAPI_WORKING_SET_EX_BLOCK Block;
  }

  [DllImport("kernel32.dll", SetLastError = true)]
  public static extern IntPtr OpenProcess(uint access, bool inherit, int pid);
  [DllImport("kernel32.dll", SetLastError = true)]
  public static extern bool CloseHandle(IntPtr h);
  [DllImport("kernel32.dll", SetLastError = true)]
  public static extern IntPtr VirtualQueryEx(IntPtr h, IntPtr addr, out MEMORY_BASIC_INFORMATION mbi, IntPtr len);
  [DllImport("kernel32.dll", SetLastError = true)]
  public static extern bool ReadProcessMemory(IntPtr h, IntPtr addr, byte[] buf, IntPtr size, out IntPtr read);
  [DllImport("psapi.dll", SetLastError = true)]
  public static extern bool QueryWorkingSetEx(IntPtr h, IntPtr info, uint len);

  const uint MEM_COMMIT = 0x1000;
  const uint PAGE_NOACCESS = 0x01;
  const int WS_BATCH = 4096;

  static long ResidentPages(IntPtr h, long baseAddr, int pageCount) {
    long valid = 0;
    int done = 0;
    int bufLen = WS_BATCH * IntPtr.Size * 2;
    IntPtr buf = Marshal.AllocHGlobal(bufLen);
    try {
      while (done < pageCount) {
        int n = Math.Min(WS_BATCH, pageCount - done);
        var infos = new PSAPI_WORKING_SET_EX_INFORMATION[n];
        for (int i = 0; i < n; ++i) { infos[i].VirtualAddress = new IntPtr(baseAddr + (long)(done + i) * 4096); }
        // pack manually to avoid layout surprises
        for (int i = 0; i < n; ++i) {
          Marshal.WriteIntPtr(buf, i * IntPtr.Size * 2, infos[i].VirtualAddress);
          Marshal.WriteIntPtr(buf, i * IntPtr.Size * 2 + IntPtr.Size, IntPtr.Zero);
        }
        if (!QueryWorkingSetEx(h, buf, (uint)(n * IntPtr.Size * 2))) break;
        for (int i = 0; i < n; ++i) {
          long flags = (long)Marshal.ReadIntPtr(buf, i * IntPtr.Size * 2 + IntPtr.Size).ToInt64();
          if ((flags & 1L) != 0) valid++;
        }
        done += n;
      }
    } finally {
      Marshal.FreeHGlobal(buf);
    }
    return valid;
  }

  static byte[] ReadBytes(IntPtr h, long addr, int count) {
    var b = new byte[count];
    IntPtr got;
    if (!ReadProcessMemory(h, new IntPtr(addr), b, new IntPtr(count), out got)) return new byte[0];
    int n = (int)got.ToInt64();
    if (n <= 0) return new byte[0];
    if (n == count) return b;
    var trim = new byte[n];
    Array.Copy(b, trim, n);
    return trim;
  }

  public static long[] Scan(int pid, double minMB, double maxMB, double minResidentMB) {
    var keep = new List<long[]>();
    IntPtr h = OpenProcess(0x0400 | 0x0010, false, pid);
    if (h == IntPtr.Zero) throw new InvalidOperationException("OpenProcess failed: " + Marshal.GetLastWin32Error());
    try {
      long addr = 0;
      int mbiSize = Marshal.SizeOf(typeof(MEMORY_BASIC_INFORMATION));
      long maxAddr = 0x7FFFFFFEFFFFL;
      while (addr >= 0 && addr < maxAddr) {
        MEMORY_BASIC_INFORMATION m;
        // NOTE: VirtualQueryEx is declared to return IntPtr (it returns the region
        // base). C# does not allow '!' on nint, so compare against IntPtr.Zero.
        if (VirtualQueryEx(h, new IntPtr(addr), out m, new IntPtr(mbiSize)) == IntPtr.Zero) break;
        long b = m.BaseAddress.ToInt64();
        long sz = m.RegionSize.ToInt64();
        if (sz <= 0) break;
        if (m.State == MEM_COMMIT && m.Type == 0x40000 /* MEM_MAPPED */ &&
            m.Protect != PAGE_NOACCESS &&
            sz >= (long)(minMB * 1048576) && sz <= (long)(maxMB * 1048576)) {
          int pages = (int)(sz / 4096);
          long res = ResidentPages(h, b, pages);
          if (res * 4096 >= (long)(minResidentMB * 1048576)) {
            keep.Add(new long[] { b, sz, res * 4096 });
          }
        }
        addr = b + sz;
      }
    } finally {
      CloseHandle(h);
    }
    long[] flat = new long[keep.Count * 3];
    for (int i = 0; i < keep.Count; ++i) {
      flat[i * 3] = keep[i][0];
      flat[i * 3 + 1] = keep[i][1];
      flat[i * 3 + 2] = keep[i][2];
    }
    return flat;
  }

  public static byte[][] Sample(int pid, long baseAddr, long size, long resident) {
    IntPtr h = OpenProcess(0x0400 | 0x0010, false, pid);
    if (h == IntPtr.Zero) throw new InvalidOperationException("OpenProcess failed: " + Marshal.GetLastWin32Error());
    try {
      var head = ReadBytes(h, baseAddr, 256);
      var mid = ReadBytes(h, baseAddr + size / 2, 128);
      long tailAt = Math.Max(0, Math.Min(size, resident) - 128);
      var tail = ReadBytes(h, baseAddr + tailAt, 128);
      return new byte[][] { head, mid, tail };
    } finally {
      CloseHandle(h);
    }
  }
}
'@
}

function Hex-Ascii([byte[]]$bytes) {
  if ($null -eq $bytes -or $bytes.Length -eq 0) { return '(unreadable)' }
  $lines = New-Object System.Collections.Generic.List[string]
  $n = [Math]::Min($bytes.Length, 64)
  for ($i = 0; $i -lt $n; $i += 16) {
    $chunk = $bytes[$i..([Math]::Min($i + 15, $n - 1))]
    $hex = ($chunk | ForEach-Object { $_.ToString('x2') }) -join ' '
    $asc = -join ($chunk | ForEach-Object { if ($_ -ge 32 -and $_ -lt 127) { [char]$_ } else { '.' } })
    $lines.Add(('    {0:x4}  {1,-47}  {2}' -f $i, $hex, $asc))
  }
  return ($lines -join "`n")
}

function Describe-Bytes([byte[]]$bytes, [string]$label) {
  if ($null -eq $bytes -or $bytes.Length -eq 0) { return "$label : (unreadable)" }
  $zero = 0
  foreach ($b in $bytes) { if ($b -eq 0) { $zero++ } }
  $distinct = ($bytes | Sort-Object -Unique).Count
  # top repeated 4-byte little-endian pattern
  $pat = @{}
  for ($i = 0; $i + 3 -lt $bytes.Length; $i += 4) {
    $v = [uint32]$bytes[$i] -bor ([uint32]$bytes[$i + 1] -shl 8) -bor ([uint32]$bytes[$i + 2] -shl 16) -bor ([uint32]$bytes[$i + 3] -shl 24)
    $pat[$v] = 1 + ($pat[$v] | ForEach-Object { $_ })
  }
  $top = $pat.GetEnumerator() | Sort-Object Value -Descending | Select-Object -First 1
  $topTxt = if ($null -ne $top) { ('0x{0:x8} x{1}/{2}' -f $top.Key, $top.Value, ($bytes.Length / 4)) } else { 'n/a' }
  return ("$label : len={0} zero={1:N1}% distinct={2} top4={3}" -f $bytes.Length, (100.0 * $zero / $bytes.Length), $distinct, $topTxt)
}

$proc = Get-Process -Id $ProcessId -ErrorAction SilentlyContinue
if ($null -eq $proc) { throw "process $ProcessId not found" }

$regions = [M5PagePrint1]::Scan($ProcessId, $MinSizeMB, $MaxSizeMB, $MinResidentMB)

$out = New-Object System.Collections.Generic.List[string]
$out.Add("M5 page fingerprint  $(Get-Date -Format 'yyyy-MM-dd HH:mm:ss')")
$out.Add("pid=$ProcessId  exe=$($proc.ProcessName)  ws=$([math]::Round($proc.WorkingSet64/1MB,3)) MB  commit=$([math]::Round($proc.PrivateMemorySize64/1MB,3)) MB")
$out.Add("filter: MEM_MAPPED committed, size $MinSizeMB..$MaxSizeMB MB, resident >= $MinResidentMB MB  -> matches=$($regions.Count / 3)")
$out.Add('')

for ($i = 0; $i -lt $regions.Count; $i += 3) {
  $b = $regions[$i]; $sz = $regions[$i + 1]; $res = $regions[$i + 2]
  $samples = [M5PagePrint1]::Sample($ProcessId, $b, $sz, $res)
  $out.Add(("region base=0x{0:X} size={1:N3} MB resident={2:N3} MB" -f $b, ($sz / 1MB), ($res / 1MB)))
  $out.Add((Describe-Bytes $samples[0] 'head'))
  $out.Add((Describe-Bytes $samples[2] 'tail'))
  $out.Add('  head hex:')
  $out.Add((Hex-Ascii $samples[0]))
  $out.Add('  mid hex:')
  $out.Add((Hex-Ascii $samples[1]))
  $out.Add('')
}

$text = $out -join "`n"
if ($OutPath -ne '') {
  $dir = Split-Path -Parent $OutPath
  if ($dir -and -not (Test-Path -LiteralPath $dir)) { $null = New-Item -ItemType Directory -Path $dir -Force }
  [System.IO.File]::WriteAllText($OutPath, $text, (New-Object System.Text.UTF8Encoding($false)))
  Write-Host "written: $OutPath"
} else {
  Write-Host $text
}