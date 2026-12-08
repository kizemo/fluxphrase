<#
  M5 二分判据：把长稳采样 CSV 换算成「每轮扰动的步长」（MB/cycle）。
  用法：
    pwsh -NoProfile -File tools\m5-bisect-steps.ps1 -CsvPath a.csv,b.csv -OutPath reports\m5\xxx-steps.txt
  判据（交接卡 t32 §17.4）：步长 <= 0.1 MB/cycle => 该档位没有固定阶跃；> 0.1 => 该档位仍在泄漏路径上。
  注意：CSV 无表头，列序 = 时间,工作集MB,扰动标记(1=本轮刚做过扰动),阶段。
#>
param(
  [Parameter(Mandatory = $true)][string[]]$CsvPath,
  [string]$OutPath = ''
)

$ErrorActionPreference = 'Stop'
$lines = New-Object System.Collections.Generic.List[string]

foreach ($csv in $CsvPath) {
  if (-not (Test-Path -LiteralPath $csv)) {
    $lines.Add("== $(Split-Path -Leaf $csv)")
    $lines.Add('   MISSING: 采样文件不存在（该档位没跑起来，不能当绿灯）')
    continue
  }

  $rows = New-Object System.Collections.Generic.List[object]
  foreach ($raw in (Get-Content -LiteralPath $csv)) {
    if ([string]::IsNullOrWhiteSpace($raw)) { continue }
    $p = $raw.Split(',')
    if ($p.Count -lt 3) { continue }
    $ws = 0.0
    if (-not [double]::TryParse($p[1].Trim(), [ref]$ws)) { continue }
    $act = 0
    [void][int]::TryParse($p[2].Trim(), [ref]$act)
    $phase = ''
    if ($p.Count -ge 4) { $phase = $p[3].Trim() }
    $rows.Add([pscustomobject]@{ T = $p[0].Trim(); WS = $ws; Act = $act; Phase = $phase })
  }

  $lines.Add("== $(Split-Path -Leaf $csv)")
  $steady = @($rows | Where-Object { $_.Phase -eq 'steady' })
  $first = 0.0; $last = 0.0
  if ($steady.Count -gt 0) { $first = $steady[0].WS; $last = $steady[-1].WS }
  $lines.Add(("   samples={0} steady={1}  steadyWS {2} -> {3} (delta {4} MB)" -f $rows.Count, $steady.Count, $first, $last, [math]::Round($last - $first, 3)))

  # 每一轮扰动后采的第一个样本，减去它前一个样本 = 这一轮显隐带来的步长
  $steps = New-Object System.Collections.Generic.List[object]
  for ($i = 1; $i -lt $rows.Count; $i++) {
    if ($rows[$i].Act -eq 1) {
      $steps.Add([pscustomobject]@{ T = $rows[$i].T; Step = [math]::Round($rows[$i].WS - $rows[$i-1].WS, 3) })
    }
  }

  if ($steps.Count -eq 0) {
    $lines.Add('   cycles(Act=1)=0  VERDICT: INVALID (没有采到扰动轮次，不能当绿灯)')
    continue
  }

  $vals = @($steps | ForEach-Object { $_.Step })
  $meanAll = [math]::Round((($vals | Measure-Object -Average).Average), 3)
  $tailCount = [Math]::Min(3, $vals.Count)
  $tail = @($vals[($vals.Count - $tailCount)..($vals.Count - 1)])
  $meanTail = [math]::Round((($tail | Measure-Object -Average).Average), 3)
  $min = ($vals | Measure-Object -Minimum).Minimum
  $max = ($vals | Measure-Object -Maximum).Maximum
  $lines.Add(("   cycles(Act=1)={0}" -f $steps.Count))
  $lines.Add(("   step_all: {0}" -f ($vals -join ', ')))
  $lines.Add(("   mean_all={0} MB/cycle  mean_last{1}={2} MB/cycle  min={3}  max={4}" -f $meanAll, $tailCount, $meanTail, $min, $max))
  $verdict = if ($meanTail -le 0.1) { 'PASS (无固定阶跃)' } else { 'FAIL (仍有固定阶跃)' }
  $lines.Add(("   VERDICT(step<=0.1MB/cycle): {0}" -f $verdict))
}

$text = ($lines -join "`r`n")
Write-Output $text
if ($OutPath -ne '') {
  $dir = Split-Path -Parent $OutPath
  if ($dir -and -not (Test-Path -LiteralPath $dir)) { New-Item -ItemType Directory -Force -Path $dir | Out-Null }
  Set-Content -LiteralPath $OutPath -Value $text -Encoding utf8
  Write-Output ("`nSAVED: {0}" -f $OutPath)
}
