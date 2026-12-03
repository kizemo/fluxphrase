# FluxPhrase M1 real-machine acceptance (6 steps + 4-level sweep).
# Console output is pure ASCII (non-ASCII escaped to \uXXXX); raw UTF-8 evidence
# is appended to build\m1-acceptance-evidence.log. Chinese needles are literals in
# this UTF-8-BOM script and compared against UTF-8-decoded log bytes (never piped).
# Exit code: 0 = all 6 steps PASS + config restored byte-exact + no residual process.
$ErrorActionPreference = 'Stop'
$repoRoot   = Split-Path -Parent $PSScriptRoot
$buildDir   = Join-Path $repoRoot 'build'
$exe        = Join-Path $buildDir 'Release\FluxPhrase.exe'
$cfgPath    = Join-Path $env:APPDATA 'FluxPhrase\config.yaml'
$logPath    = Join-Path $env:LOCALAPPDATA 'FluxPhrase\logs\fluxphrase.log'
$evPath     = Join-Path $buildDir 'm1-acceptance-evidence.log'
$backupPath = Join-Path $buildDir 'm1-config-backup.yaml'
$utf8NoBom  = New-Object System.Text.UTF8Encoding($false)

# ---- needles (UTF-8-BOM script literals; compared in-memory, never Write-Host raw) ----
$needleTray   = '托盘图标已注册'
$needleSecond = '检测到已有实例'
$needleExit   = 'FluxPhrase 退出'   # full needle; bare '退出' would also match '静默退出'
$WM_CLOSE     = 0x0010

Add-Type -Namespace Win32 -Name Native -MemberDefinition @'
[DllImport("user32.dll", CharSet=CharSet.Unicode, SetLastError=true)]
public static extern IntPtr FindWindowW(string lpClassName, string lpWindowName);
[DllImport("user32.dll", SetLastError=true)]
public static extern bool PostMessageW(IntPtr hWnd, uint Msg, IntPtr wParam, IntPtr lParam);
[DllImport("user32.dll")]
public static extern IntPtr GetThreadDesktop(uint dwThreadId);
[DllImport("kernel32.dll")]
public static extern uint GetCurrentThreadId();
[DllImport("user32.dll", CharSet=CharSet.Unicode, SetLastError=true)]
public static extern bool GetUserObjectInformationW(IntPtr hObj, int nIndex, System.Text.StringBuilder pvInfo, uint nLength, out uint lpnLengthNeeded);
'@

function ToAscii([string]$s) {
  if ($null -eq $s) { return '' }
  $sb = New-Object System.Text.StringBuilder
  foreach ($ch in $s.ToCharArray()) {
    $c = [int]$ch
    if ($c -ge 32 -and $c -le 126) { [void]$sb.Append($ch) }
    elseif ($c -eq 10) { [void]$sb.Append('\n') }
    elseif ($c -eq 13) { [void]$sb.Append('\r') }
    elseif ($c -eq 9)  { [void]$sb.Append('\t') }
    else { [void]$sb.Append(('\u{0:X4}' -f $c)) }
  }
  return $sb.ToString()
}
function Say([string]$m) { Write-Host (ToAscii $m) }
function Ev([string]$tag, [string]$raw) {
  [System.IO.File]::AppendAllText($evPath, "[$tag] $raw`n", $utf8NoBom)
  Say ("  [$tag] " + $raw)
}
function Stamp { return (Get-Date -Format 'yyyy-MM-dd HH:mm:ss') }

function Get-LogLength { if (Test-Path $logPath) { (Get-Item $logPath).Length } else { 0 } }
function Read-LogDelta([long]$start) {
  if (-not (Test-Path $logPath)) { return '' }
  $fs = [System.IO.File]::Open($logPath, [System.IO.FileMode]::Open, [System.IO.FileAccess]::Read, [System.IO.FileShare]::ReadWrite)
  try {
    if ($fs.Length -lt $start) { throw "log shrank: $($fs.Length) < $start (rotation?)" }
    $len = $fs.Length - $start
    if ($len -le 0) { return '' }
    $fs.Seek($start, [System.IO.SeekOrigin]::Begin) | Out-Null
    $buf = New-Object byte[] $len
    $read = $fs.Read($buf, 0, [int]$len)
    return [System.Text.Encoding]::UTF8.GetString($buf, 0, $read)
  } finally { $fs.Dispose() }
}
function Count-Tag([string]$text, [string]$tag) {
  $c = 0; $i = 0
  while (($i = $text.IndexOf($tag, $i)) -ge 0) { $c++; $i += $tag.Length }
  return $c
}
function Get-AppProcs { return @(Get-Process -Name FluxPhrase -ErrorAction SilentlyContinue) }
function Start-AppInstance {
  return (Start-Process -FilePath $exe -WorkingDirectory $repoRoot -PassThru)
}
function Wait-Ready([long]$startLen, [int]$timeoutMs = 15000) {
  $sw = [System.Diagnostics.Stopwatch]::StartNew()
  $delta = ''
  while ($sw.ElapsedMilliseconds -lt $timeoutMs) {
    $delta = Read-LogDelta $startLen
    if ($delta.Contains($needleTray)) { return $delta }
    Start-Sleep -Milliseconds 200
  }
  return (Read-LogDelta $startLen)
}
function Stop-Current($p, [long]$startLen) {
  $h = [Win32.Native]::FindWindowW('FluxPhraseTrayHost', 'FluxPhrase')
  $postOk = $false
  if ($h -ne [IntPtr]::Zero) { $postOk = [Win32.Native]::PostMessageW($h, $WM_CLOSE, [IntPtr]::Zero, [IntPtr]::Zero) }
  $exited = $false
  if ($postOk -and $null -ne $p) { $exited = $p.WaitForExit(10000) }
  $code = -999
  if ($exited) { $code = $p.ExitCode }
  $delta = Read-LogDelta $startLen
  return [pscustomobject]@{ Hwnd = $h; PostOk = $postOk; Exited = $exited; Code = $code; Delta = $delta }
}

# config bytes always derived from the ORIGINAL snapshot (no drift)
$script:origBytes = $null
$script:origSha   = ''
function Set-ConfigLevel([string]$lvl) {
  if ($lvl -eq 'error') {
    [System.IO.File]::WriteAllBytes($cfgPath, $script:origBytes)
  } else {
    $text = [System.Text.Encoding]::UTF8.GetString($script:origBytes)
    if (-not $text.Contains('log_level: error')) { throw 'original config lacks log_level: error anchor' }
    $new = $text.Replace('log_level: error', "log_level: $lvl")
    [System.IO.File]::WriteAllBytes($cfgPath, [System.Text.Encoding]::UTF8.GetBytes($new))
  }
  $check = [System.Text.Encoding]::UTF8.GetString([System.IO.File]::ReadAllBytes($cfgPath))
  if (-not $check.Contains("log_level: $lvl")) { throw "config write verify failed for $lvl" }
}
function Restore-ConfigOriginal {
  $bk = [System.IO.File]::ReadAllBytes($backupPath)
  [System.IO.File]::WriteAllBytes($cfgPath, $bk)
}

$R = [ordered]@{ STEP1='NOT_RUN'; STEP2='NOT_RUN'; STEP3='NOT_RUN'; STEP4='NOT_RUN'; STEP5='NOT_RUN'; STEP6='NOT_RUN' }
$cur = $null
$wsBytes = -1; $exeBytes = -1; $restoreMatch = $false; $residual = -1; $abortMsg = ''

try {
  [System.IO.File]::WriteAllText($evPath, '', $utf8NoBom)
  Say ('=== FluxPhrase M1 acceptance === ' + (Stamp))
  Say ("REPO=$repoRoot")
  Say ("EXE=$exe")
  Say ("CFG=$cfgPath")
  Say ("LOG=$logPath")

  # ---- preflight ----
  if (-not (Test-Path $exe)) { throw 'exe missing' }
  $preCount = (Get-AppProcs).Count
  Say ("PREFLIGHT_FLUXPROC=$preCount")
  if ($preCount -ne 0) { throw 'a FluxPhrase process is already running; abort (shared mutex hazard)' }
  if (-not (Test-Path $cfgPath)) { throw 'real config.yaml missing; abort' }
  $script:origBytes = [System.IO.File]::ReadAllBytes($cfgPath)
  $script:origSha = (Get-FileHash $cfgPath -Algorithm SHA256).Hash
  [System.IO.File]::WriteAllBytes($backupPath, $script:origBytes)
  $bkSha = (Get-FileHash $backupPath -Algorithm SHA256).Hash
  Say ("CONFIG_ORIG_LEN=" + $script:origBytes.Length)
  Say ("CONFIG_ORIG_SHA256=" + $script:origSha)
  Say ("CONFIG_BACKUP_SHA256=" + $bkSha)
  Say ("CONFIG_BACKUP_MATCH=" + ($bkSha -eq $script:origSha))
  if ($bkSha -ne $script:origSha) { throw 'backup sha mismatch' }
  $origText = [System.Text.Encoding]::UTF8.GetString($script:origBytes)
  if (-not $origText.Contains('log_level: error')) { throw 'original config is not error level; abort (brief precondition)' }
  Ev 'PREFLIGHT config original' $origText

  # desktop name (informational; programmatic evidence is primary, no screenshot taken)
  $hDesk = [Win32.Native]::GetThreadDesktop([Win32.Native]::GetCurrentThreadId())
  $sb = New-Object System.Text.StringBuilder 256
  $needed = [uint32]0
  [Win32.Native]::GetUserObjectInformationW($hDesk, 2, $sb, [uint32]256, [ref]$needed) | Out-Null
  Say ("DESKTOP=" + $sb.ToString())

  $len0 = Get-LogLength
  Say ("LOG_BASELINE_LEN=$len0")
  if (Test-Path $logPath) {
    $head = [System.IO.File]::ReadAllBytes($logPath) | Select-Object -First 3
    $isBom = ($head.Count -ge 3 -and $head[0] -eq 0xEF -and $head[1] -eq 0xBB -and $head[2] -eq 0xBF)
    Say ("LOG_UTF8_NO_BOM=" + (-not $isBom))
  }

  # ---- STEP 1: tray resident at error (original config) ----
  Say ('--- STEP 1: tray resident --- ' + (Stamp))
  $len1 = Get-LogLength
  $p1 = Start-AppInstance
  $cur = $p1
  $delta1 = Wait-Ready $len1
  $alive1 = -not $p1.HasExited
  $count1 = (Get-AppProcs).Count
  $pass1 = $alive1 -and $delta1.Contains($needleTray) -and $count1 -eq 1
  $R.STEP1 = $(if ($pass1) { 'PASS' } else { 'FAIL' })
  Say ("STEP1_PID=" + $p1.Id + " ALIVE=$alive1 PROCCOUNT=$count1 TRAY_NEEDLE=" + $delta1.Contains($needleTray))
  Ev 'STEP1 delta' $delta1
  Say ("[" + $R.STEP1 + "] STEP1")
  if (-not $pass1) { throw 'STEP1 failed; cannot continue' }

  # ---- STEP 2: second instance exits 0, count stays 1 ----
  Say ('--- STEP 2: second instance --- ' + (Stamp))
  $len2 = Get-LogLength
  $p2 = Start-AppInstance
  $exited2 = $p2.WaitForExit(10000)
  $code2 = -999; if ($exited2) { $code2 = $p2.ExitCode }
  $delta2 = Read-LogDelta $len2
  $count2 = (Get-AppProcs).Count
  $firstAlive2 = -not $p1.HasExited
  $pass2 = $exited2 -and $code2 -eq 0 -and $count2 -eq 1 -and $firstAlive2 -and $delta2.Contains($needleSecond)
  $R.STEP2 = $(if ($pass2) { 'PASS' } else { 'FAIL' })
  Say ("STEP2_EXITED=$exited2 EXITCODE=$code2 PROCCOUNT=$count2 FIRST_ALIVE=$firstAlive2 SECOND_NEEDLE=" + $delta2.Contains($needleSecond))
  Ev 'STEP2 delta' $delta2
  Say ("[" + $R.STEP2 + "] STEP2")

  # ---- STEP 3: config info -> restart -> INFO; restore error -> restart -> no INFO ----
  Say ('--- STEP 3: config restart contrast --- ' + (Stamp))
  $lenS1 = Get-LogLength
  $stop1 = Stop-Current $p1 $lenS1
  Ev 'STEP3 stop-first delta (error exit)' $stop1.Delta
  Say ("STEP3_STOP1_EXITED=" + $stop1.Exited + " CODE=" + $stop1.Code)

  Set-ConfigLevel 'info'
  $lenA = Get-LogLength
  $pA = Start-AppInstance; $cur = $pA
  $deltaA = Wait-Ready $lenA
  $infoA = $deltaA.Contains('[INFO]')
  $passA = (-not $pA.HasExited) -and $deltaA.Contains($needleTray) -and $infoA
  Say ("STEP3A_INFO_PRESENT=$infoA TRAY_NEEDLE=" + $deltaA.Contains($needleTray))
  Ev 'STEP3A delta (info)' $deltaA
  $lenSA = Get-LogLength
  $stopA = Stop-Current $pA $lenSA
  Ev 'STEP3 stop-info delta (info exit)' $stopA.Delta

  Restore-ConfigOriginal
  $lenB = Get-LogLength
  $pB = Start-AppInstance; $cur = $pB
  $deltaB = Wait-Ready $lenB
  $infoB = $deltaB.Contains('[INFO]')
  $passB = (-not $pB.HasExited) -and $deltaB.Contains($needleTray) -and (-not $infoB)
  Say ("STEP3B_INFO_PRESENT=$infoB TRAY_NEEDLE=" + $deltaB.Contains($needleTray))
  Ev 'STEP3B delta (error)' $deltaB
  $pass3 = $stop1.Exited -and $passA -and $stopA.Exited -and $passB
  $R.STEP3 = $(if ($pass3) { 'PASS' } else { 'FAIL' })
  Say ("[" + $R.STEP3 + "] STEP3 (reverse contrast: info=$infoA error=$infoB)")

  # ---- STEP 4: 4-level sweep + tag consistency ----
  Say ('--- STEP 4: level sweep --- ' + (Stamp))
  $lenSB = Get-LogLength
  $stopB = Stop-Current $pB $lenSB
  Ev 'STEP4 stop-error delta' $stopB.Delta

  Set-ConfigLevel 'debug'
  $lenD = Get-LogLength
  $pD = Start-AppInstance; $cur = $pD
  $deltaD = Wait-Ready $lenD
  Ev 'STEP4 delta (debug)' $deltaD
  $lenSD = Get-LogLength
  $stopD = Stop-Current $pD $lenSD
  Ev 'STEP4 stop-debug delta' $stopD.Delta

  Set-ConfigLevel 'warn'
  $lenW = Get-LogLength
  $pW = Start-AppInstance; $cur = $pW
  $deltaW = Wait-Ready $lenW
  Ev 'STEP4 delta (warn)' $deltaW
  $lenSW = Get-LogLength
  $stopW = Stop-Current $pW $lenSW
  Ev 'STEP4 stop-warn delta' $stopW.Delta

  Restore-ConfigOriginal
  $lenF = Get-LogLength
  $pF = Start-AppInstance; $cur = $pF
  $deltaF = Wait-Ready $lenF
  Ev 'STEP4 delta (final error, resident for step5/6)' $deltaF

  # phase -> expected tag map (app emits at configured level; second-instance fixed ERROR)
  $errText  = $delta1 + $delta2 + $stop1.Delta + $deltaB + $stopB.Delta + $deltaF
  $infoText = $deltaA + $stopA.Delta
  $dbgText  = $deltaD + $stopD.Delta
  $wrnText  = $deltaW + $stopW.Delta
  function Foreign([string]$t, [string]$own) {
    $n = 0
    foreach ($tag in @('[DEBUG]','[INFO]','[WARN]','[ERROR]')) { if ($tag -ne $own) { $n += (Count-Tag $t $tag) } }
    return $n
  }
  $errOwn  = Count-Tag $errText '[ERROR]'; $errForeign = Foreign $errText '[ERROR]'
  $infoOwn = Count-Tag $infoText '[INFO]'; $infoForeign = Foreign $infoText '[INFO]'
  $dbgOwn  = Count-Tag $dbgText '[DEBUG]'; $dbgForeign = Foreign $dbgText '[DEBUG]'
  $wrnOwn  = Count-Tag $wrnText '[WARN]';  $wrnForeign = Foreign $wrnText '[WARN]'
  Say ("STEP4_ERROR own=$errOwn foreign=$errForeign")
  Say ("STEP4_INFO  own=$infoOwn foreign=$infoForeign")
  Say ("STEP4_DEBUG own=$dbgOwn foreign=$dbgForeign")
  Say ("STEP4_WARN  own=$wrnOwn foreign=$wrnForeign")
  $pass4 = ($errOwn -ge 1 -and $errForeign -eq 0) -and ($infoOwn -ge 1 -and $infoForeign -eq 0) -and
           ($dbgOwn -ge 1 -and $dbgForeign -eq 0) -and ($wrnOwn -ge 1 -and $wrnForeign -eq 0)
  $R.STEP4 = $(if ($pass4) { 'PASS' } else { 'FAIL' })
  Ev 'STEP4 emission inventory' 'app emission points: main.cpp:105/113/115 write at configured level; main.cpp:79/110 fixed kError. NO emission below configured min level => real-machine evidence proves config->level-tag mapping + restart-to-apply. The drop-filter (Logging.cpp:227 level<min_level_) is proven by unit test logging_filters_below_min_level + Task3 mutation (filter always-accept => that test red), NOT by app emission. Absence of a sub-min tag is not filter proof.'
  Say ("[" + $R.STEP4 + "] STEP4")

  # ---- STEP 5: idle 600 s, WorkingSet64 <= 20 MB ----
  Say ('--- STEP 5: idle working set (real 600 s wait) --- ' + (Stamp))
  $cur.Refresh()
  $wsBefore = $cur.WorkingSet64
  Say ("STEP5_WS_BEFORE_BYTES=$wsBefore")
  Start-Sleep -Seconds 600
  $cur.Refresh()
  $alive5 = -not $cur.HasExited
  $wsBytes = $cur.WorkingSet64
  $limit = 20 * 1024 * 1024
  $exeBytes = (Get-Item $exe).Length
  $pass5 = $alive5 -and $wsBytes -le $limit
  $R.STEP5 = $(if ($pass5) { 'PASS' } else { 'FAIL' })
  Say ("STEP5_ALIVE=$alive5 WS_BYTES=$wsBytes WS_MB=" + [math]::Round($wsBytes / 1MB, 3) + " LIMIT_BYTES=$limit EXE_BYTES=$exeBytes")
  Ev 'STEP5 working set' "WS_BEFORE=$wsBefore WS_AFTER_600s=$wsBytes LIMIT=$limit EXE_BYTES=$exeBytes ALIVE=$alive5"
  Say ("[" + $R.STEP5 + "] STEP5")

  # ---- STEP 6: WM_CLOSE -> exit -> 'FluxPhrase 退出' ----
  Say ('--- STEP 6: WM_CLOSE exit path --- ' + (Stamp))
  $len6 = Get-LogLength
  $h6 = [Win32.Native]::FindWindowW('FluxPhraseTrayHost', 'FluxPhrase')
  $post6 = $false
  if ($h6 -ne [IntPtr]::Zero) { $post6 = [Win32.Native]::PostMessageW($h6, $WM_CLOSE, [IntPtr]::Zero, [IntPtr]::Zero) }
  $exited6 = $false
  if ($post6) { $exited6 = $cur.WaitForExit(10000) }
  $code6 = -999; if ($exited6) { $code6 = $cur.ExitCode }
  $delta6 = Read-LogDelta $len6
  $pass6 = ($h6 -ne [IntPtr]::Zero) -and $post6 -and $exited6 -and $code6 -eq 0 -and $delta6.Contains($needleExit)
  $R.STEP6 = $(if ($pass6) { 'PASS' } else { 'FAIL' })
  Say ("STEP6_HWND_NONZERO=" + ($h6 -ne [IntPtr]::Zero) + " POST=$post6 EXITED=$exited6 EXITCODE=$code6 EXIT_NEEDLE=" + $delta6.Contains($needleExit))
  Ev 'STEP6 delta' $delta6
  Say ("[" + $R.STEP6 + "] STEP6")
  $cur = $null
}
catch {
  $abortMsg = $_.Exception.Message
  Say ('[FAIL] EXCEPTION ' + $abortMsg)
  Ev 'EXCEPTION' $abortMsg
}
finally {
  # residual cleanup: graceful then force
  $procs = Get-AppProcs
  foreach ($pr in $procs) {
    $h = [Win32.Native]::FindWindowW('FluxPhraseTrayHost', 'FluxPhrase')
    $gone = $false
    if ($h -ne [IntPtr]::Zero) {
      [Win32.Native]::PostMessageW($h, $WM_CLOSE, [IntPtr]::Zero, [IntPtr]::Zero) | Out-Null
      $gone = $pr.WaitForExit(5000)
    }
    if (-not $gone) { Stop-Process -Id $pr.Id -Force -ErrorAction SilentlyContinue; $pr.WaitForExit(5000) | Out-Null }
  }
  $residual = (Get-AppProcs).Count
  # restore config original bytes + SHA proof
  if (Test-Path $backupPath) {
    Restore-ConfigOriginal
    $nowSha = (Get-FileHash $cfgPath -Algorithm SHA256).Hash
    $restoreMatch = ($nowSha -eq $script:origSha)
    Say ("CONFIG_RESTORED_SHA256=" + $nowSha)
    Say ("CONFIG_RESTORE_MATCH=" + $restoreMatch)
    Ev 'CONFIG restore' "orig=$($script:origSha) restored=$nowSha match=$restoreMatch"
  }
  Say ('--- SUMMARY --- ' + (Stamp))
  foreach ($k in $R.Keys) { Say ("$k=" + $R[$k]) }
  Say ("RESIDUAL_PROC=$residual")
  Say ("CONFIG_RESTORE_MATCH=$restoreMatch")
  $allPass = ($R.STEP1 -eq 'PASS') -and ($R.STEP2 -eq 'PASS') -and ($R.STEP3 -eq 'PASS') -and
             ($R.STEP4 -eq 'PASS') -and ($R.STEP5 -eq 'PASS') -and ($R.STEP6 -eq 'PASS')
  $ok = $allPass -and $restoreMatch -and $residual -eq 0
  Say ('ACCEPTANCE_ALL_PASS=' + $allPass)
  Say ('ACCEPTANCE_RESULT=' + $(if ($ok) { 'PASS' } else { 'FAIL' }))
  if ($abortMsg) { Say ('ABORT_MSG=' + $abortMsg) }
  $script:exitCode = $(if ($ok) { 0 } else { 1 })
}
exit $script:exitCode