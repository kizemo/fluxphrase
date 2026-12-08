<#
  M5 内存地图探针 v3：VirtualQueryEx 枚举区域 + QueryWorkingSetEx 逐页判驻留，
  拆出「工作集增长落在哪一类内存 / 哪个模块 / 哪个映射文件」。

  为什么要它：交接卡 t32 §17.3 的观测是「私有提交恒定、工作集单边涨」，
  只靠 GetProcessMemoryInfo 的总量看不出哪块内存在涨。按区域拆开才能定位病灶。

  v3 修正（v2 的 QueryWorkingSet 签名是自造的，恒 0 驻留）：
    - 改用 QueryWorkingSetEx + PSAPI_WORKING_SET_EX_INFORMATION 逐页查询：
      调用方填 VirtualAddress，返回 Flags；bit0=Valid(驻留)，bit15=Shared(与其他进程共享)。
    - 模块归属改按地址区间（GetModuleInformation 的 base+SizeOfImage）二分查找，
      不再用「字符串长度最长」这种错误判据。
    - MEM_MAPPED / MEM_IMAGE 区域补 GetMappedFileNameW，直接给出映射文件名。

  用法：
    pwsh -NoProfile -File tools\m5-region-map.ps1 -ProcessId 12345 -SampleSeconds 15 -Samples 12 -OutPath reports\m5\region-map.csv
  产物：CSV 每行 = 一次采样里的一个区域
        （T,kind,base,sizeMB,type,name,residentMB,sharedMB,procWsMB,procCommitMB）；
        kind=TOTAL 为合计，kind=CLASS 为按 MEM_IMAGE/MEM_MAPPED/MEM_PRIVATE 的分类合计。
#>
param(
  [Parameter(Mandatory = $true)][int]$ProcessId,
  [int]$SampleSeconds = 15,
  [int]$Samples = 12,
  [string]$OutPath = '',
  [int]$PageCap = 2000000
)

$ErrorActionPreference = 'Stop'

Add-Type -TypeDefinition @'
using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
using System.Text;

public static class M5RegionMap3 {
  [StructLayout(LayoutKind.Sequential)]
  public struct MBI {
    public IntPtr BaseAddress;
    public IntPtr AllocationBase;
    public uint AllocationProtect;
    public IntPtr RegionSize;
    public uint State;
    public uint Protect;
    public uint Type;
  }

  [StructLayout(LayoutKind.Sequential)]
  struct WS_EX_INFO { public IntPtr VirtualAddress; public ulong Flags; }

  [StructLayout(LayoutKind.Sequential)]
  struct MODULEINFO { public IntPtr lpBaseOfDll; public uint SizeOfImage; public IntPtr EntryPoint; }

  [DllImport("kernel32.dll", SetLastError = true)]
  static extern IntPtr OpenProcess(uint access, bool inherit, int pid);
  [DllImport("kernel32.dll", SetLastError = true)]
  static extern bool VirtualQueryEx(IntPtr h, IntPtr addr, out MBI mbi, IntPtr len);
  [DllImport("kernel32.dll", SetLastError = true)]
  static extern bool CloseHandle(IntPtr h);
  [DllImport("psapi.dll", SetLastError = true)]
  static extern bool QueryWorkingSetEx(IntPtr h, IntPtr pv, uint cb);
  [DllImport("psapi.dll", SetLastError = true)]
  static extern bool EnumProcessModulesEx(IntPtr h, IntPtr lphModule, uint cb, out uint needed, uint filter);
  [DllImport("psapi.dll", SetLastError = true)]
  static extern bool GetModuleInformation(IntPtr h, IntPtr hMod, out MODULEINFO mi, uint cb);
  [DllImport("psapi.dll", CharSet = CharSet.Unicode, SetLastError = true)]
  static extern uint GetModuleFileNameExW(IntPtr h, IntPtr hMod, StringBuilder name, uint size);
  [DllImport("psapi.dll", CharSet = CharSet.Unicode, SetLastError = true)]
  static extern uint GetMappedFileNameW(IntPtr h, IntPtr addr, StringBuilder name, uint size);

  const uint MEM_COMMIT = 0x1000;
  const uint LIST_MODULES_ALL = 0x03;

  public class Row {
    public long Base;
    public long Size;
    public string Type;
    public string Name;
    public long Resident;
    public long Shared;
  }

  public class Snap {
    public List<Row> Rows = new List<Row>();
    public long TotalResident;
    public long SharedResident;
    public long ImageResident;
    public long ImageShared;
    public long MappedResident;
    public long MappedShared;
    public long PrivateResident;
    public long PrivateShared;
    public long OtherResident;
    public long QueriedPages;
    public long ValidPages;
    public long UnmatchedPages;
  }

  static string TypeName(uint t) {
    switch (t) {
      case 0x20000: return "MEM_PRIVATE";
      case 0x40000: return "MEM_MAPPED";
      case 0x1000000: return "MEM_IMAGE";
      default: return "MEM_OTHER";
    }
  }

  public static Snap Take(int pid) {
    var snap = new Snap();
    IntPtr h = OpenProcess(0x0410, false, pid);  // PROCESS_QUERY_INFORMATION|PROCESS_VM_READ
    if (h == IntPtr.Zero) throw new InvalidOperationException("OpenProcess failed: " + Marshal.GetLastWin32Error());
    try {
      // 1) 区域表
      var bases = new List<long>();
      var sizes = new List<long>();
      var types = new List<string>();
      int mbiSize = Marshal.SizeOf(typeof(MBI));
      long addr = 0;
      while (true) {
        MBI m;
        if (!VirtualQueryEx(h, new IntPtr(addr), out m, new IntPtr(mbiSize))) break;
        long b = m.BaseAddress.ToInt64();
        long sz = m.RegionSize.ToInt64();
        if (sz <= 0) break;
        if (m.State == MEM_COMMIT) {
          bases.Add(b); sizes.Add(sz); types.Add(TypeName(m.Type));
        }
        long next = b + sz;
        if (next <= addr) break;
        addr = next;
      }
      if (bases.Count == 0) throw new InvalidOperationException("no committed regions enumerated");

      // 2) 模块表（按地址区间）
      var modBases = new List<long>();
      var modEnds = new List<long>();
      var modNames = new List<string>();
      int modBufSize = 4 * 1024 * 1024;
      IntPtr modBuf = Marshal.AllocHGlobal(modBufSize);
      try {
        uint needed = 0;
        if (EnumProcessModulesEx(h, modBuf, (uint)modBufSize, out needed, LIST_MODULES_ALL)) {
          int count = (int)(needed / IntPtr.Size);
          var sb = new StringBuilder(1024);
          for (int i = 0; i < count; i++) {
            IntPtr hMod = Marshal.ReadIntPtr(modBuf, i * IntPtr.Size);
            MODULEINFO mi;
            if (!GetModuleInformation(h, hMod, out mi, (uint)Marshal.SizeOf(typeof(MODULEINFO)))) continue;
            sb.Length = 0;
            string nm = "";
            if (GetModuleFileNameExW(h, hMod, sb, (uint)sb.Capacity) > 0) nm = sb.ToString();
            if (nm.Length == 0) continue;
            modBases.Add(mi.lpBaseOfDll.ToInt64());
            modEnds.Add(mi.lpBaseOfDll.ToInt64() + (long)mi.SizeOfImage);
            modNames.Add(nm);
          }
        }
      } finally { Marshal.FreeHGlobal(modBuf); }

      // 3) 候选页（每个提交页一个地址）
      var pages = new List<IntPtr>(65536);
      for (int r = 0; r < bases.Count; r++) {
        long b = bases[r];
        long sz = sizes[r];
        long first = b & ~0xFFFL;
        long last = (b + sz) & ~0xFFFL;
        for (long p = first; p < last; p += 0x1000) {
          pages.Add(new IntPtr(p));
          if (pages.Count >= 2000000) break;  // PageCap 兜底，防超大地址空间拖死
        }
        if (pages.Count >= 2000000) break;
      }
      snap.QueriedPages = pages.Count;

      var resident = new long[bases.Count];
      var sharedCnt = new long[bases.Count];

      // 4) QueryWorkingSetEx 分批查询
      const int chunk = 65536;
      IntPtr buf = Marshal.AllocHGlobal(chunk * 16);
      try {
        for (int off = 0; off < pages.Count; off += chunk) {
          int n = Math.Min(chunk, pages.Count - off);
          for (int i = 0; i < n; i++) Marshal.WriteIntPtr(buf, i * 16, pages[off + i]);
          if (!QueryWorkingSetEx(h, buf, (uint)(n * 16))) {
            throw new InvalidOperationException("QueryWorkingSetEx failed: " + Marshal.GetLastWin32Error());
          }
          for (int i = 0; i < n; i++) {
            ulong flags = (ulong)Marshal.ReadInt64(buf, i * 16 + 8);
            if ((flags & 1UL) == 0UL) continue;              // bit0 Valid=0 ⇒ 未驻留
            bool sh = ((flags >> 15) & 1UL) == 1UL;          // bit15 Shared
            long va = pages[off + i].ToInt64();
            int ri = FindRegion(bases, sizes, va);
            if (ri < 0) { snap.UnmatchedPages++; continue; }
            snap.ValidPages++;
            resident[ri]++;
            if (sh) sharedCnt[ri]++;
          }
        }
      } finally { Marshal.FreeHGlobal(buf); }

      // 5) 落行 + 分类合计 + 名字解析
      var sb2 = new StringBuilder(1024);
      for (int r = 0; r < bases.Count; r++) {
        if (resident[r] == 0) continue;
        string tname = types[r];
        string name = "";
        if (tname == "MEM_IMAGE") {
          int mi2 = FindModule(modBases, modEnds, bases[r]);
          if (mi2 >= 0) name = ShortName(modNames[mi2]);
        }
        if (name.Length == 0) {
          sb2.Length = 0;
          if (GetMappedFileNameW(h, new IntPtr(bases[r]), sb2, (uint)sb2.Capacity) > 0) name = sb2.ToString();
        }
        snap.Rows.Add(new Row {
          Base = bases[r], Size = sizes[r], Type = tname, Name = name,
          Resident = resident[r], Shared = sharedCnt[r]
        });
        snap.TotalResident += resident[r];
        snap.SharedResident += sharedCnt[r];
        if (tname == "MEM_IMAGE") { snap.ImageResident += resident[r]; snap.ImageShared += sharedCnt[r]; }
        else if (tname == "MEM_MAPPED") { snap.MappedResident += resident[r]; snap.MappedShared += sharedCnt[r]; }
        else if (tname == "MEM_PRIVATE") { snap.PrivateResident += resident[r]; snap.PrivateShared += sharedCnt[r]; }
        else snap.OtherResident += resident[r];
      }
    } finally { CloseHandle(h); }
    return snap;
  }

  static int FindRegion(List<long> bases, List<long> sizes, long va) {
    int lo = 0, hi = bases.Count - 1, best = -1;
    while (lo <= hi) {
      int mid = (lo + hi) / 2;
      if (bases[mid] <= va) { best = mid; lo = mid + 1; } else { hi = mid - 1; }
    }
    if (best < 0) return -1;
    if (va < bases[best] + sizes[best]) return best;
    return -1;
  }

  static int FindModule(List<long> bases, List<long> ends, long va) {
    int lo = 0, hi = bases.Count - 1, best = -1;
    while (lo <= hi) {
      int mid = (lo + hi) / 2;
      if (bases[mid] <= va) { best = mid; lo = mid + 1; } else { hi = mid - 1; }
    }
    if (best < 0) return -1;
    if (va < ends[best]) return best;
    return -1;
  }

  static string ShortName(string path) {
    int i = path.LastIndexOf('\\');
    return i >= 0 ? path.Substring(i + 1) : path;
  }
}
'@

function Format-Mb([long]$pages) { [math]::Round($pages * 4096 / 1MB, 3) }

if ($null -eq (Get-Process -Id $ProcessId -ErrorAction SilentlyContinue)) { throw "process $ProcessId not found" }
Write-Host ("region-map v3 sampling pid={0} samples={1} every={2}s" -f $ProcessId, $Samples, $SampleSeconds)

$rows = New-Object System.Collections.Generic.List[string]
$rows.Add('T,kind,base,sizeMB,type,name,residentMB,sharedMB,procWsMB,procCommitMB')

for ($s = 0; $s -lt $Samples; $s++) {
  $proc = Get-Process -Id $ProcessId -ErrorAction SilentlyContinue
  if ($null -eq $proc) { Write-Host 'process gone, stop'; break }
  $proc.Refresh()
  $wsMb = [math]::Round($proc.WorkingSet64 / 1MB, 3)
  $commitMb = [math]::Round($proc.PrivateMemorySize64 / 1MB, 3)
  try {
    $snap = [M5RegionMap3]::Take($ProcessId)
  } catch {
    Write-Host ("sample failed: {0}" -f $_.Exception.Message)
    break
  }
  $t = (Get-Date).ToString('s')
  $rows.Add(("{0},TOTAL,0x0,0,ALL,,{1},{2},{3},{4}" -f $t, (Format-Mb $snap.TotalResident), (Format-Mb $snap.SharedResident), $wsMb, $commitMb))
  $rows.Add(("{0},CLASS,0x0,0,MEM_IMAGE,,{1},{2},," -f $t, (Format-Mb $snap.ImageResident), (Format-Mb $snap.ImageShared)))
  $rows.Add(("{0},CLASS,0x0,0,MEM_MAPPED,,{1},{2},," -f $t, (Format-Mb $snap.MappedResident), (Format-Mb $snap.MappedShared)))
  $rows.Add(("{0},CLASS,0x0,0,MEM_PRIVATE,,{1},{2},," -f $t, (Format-Mb $snap.PrivateResident), (Format-Mb $snap.PrivateShared)))
  foreach ($r in $snap.Rows) {
    $nm = ''
    if ($r.Name -ne '') { $nm = $r.Name.Replace(',', ';') }
    # $r.Size 是字节数，Format-Mb 的形参是页数 ⇒ 必须 /4096（v3 曾直接把字节当页数，size 列被放大 4096 倍）
    $rows.Add(("{0},REGION,0x{1},{2},{3},{4},{5},{6},," -f $t, $r.Base.ToString('X'), (Format-Mb ($r.Size / 4096)), $r.Type, $nm, (Format-Mb $r.Resident), (Format-Mb $r.Shared)))
  }
  Write-Host ("sample {0}: ws={1} commit={2} | resident={3} shared={4} image={5} mapped={6} private={7} | pages valid={8}/{9} unmatched={10}" -f `
    $t, $wsMb, $commitMb, (Format-Mb $snap.TotalResident), (Format-Mb $snap.SharedResident), `
    (Format-Mb $snap.ImageResident), (Format-Mb $snap.MappedResident), (Format-Mb $snap.PrivateResident), `
    $snap.ValidPages, $snap.QueriedPages, $snap.UnmatchedPages)
  if ($s -lt ($Samples - 1)) { Start-Sleep -Seconds $SampleSeconds }
}

$text = ($rows -join "`r`n")
if ($OutPath -ne '') {
  $dir = Split-Path -Parent $OutPath
  if ($dir -and -not (Test-Path -LiteralPath $dir)) { New-Item -ItemType Directory -Force -Path $dir | Out-Null }
  Set-Content -LiteralPath $OutPath -Value $text -Encoding utf8
  Write-Host ("SAVED: {0}" -f $OutPath)
} else {
  Write-Output $text
}