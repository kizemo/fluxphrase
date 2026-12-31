# Assert that the installer-URL checks in tools\update-site-manifest.ps1 have teeth.
# Pure ASCII on purpose (Windows PowerShell 5.1 reads a BOM-less .ps1 as ANSI).
#
# Case 1 (positive): the script as committed builds a valid URL and exits 0.
# Case 2 (negative): the same script with the historical interpolation bug
#   ("$siteUrl/$expectedName?v=..." instead of "$siteUrl/${expectedName}?v=...")
#   must be rejected by the new .exe assertion instead of shipping a 404 URL.
#
# The script copy runs against a temp site dir because its $siteDir follows
# $PSScriptRoot, so the repository copy of site\fluxphrase\version.json is untouched.
#
# Usage: powershell -ExecutionPolicy Bypass -File reports\probe-manifest-url-assert.ps1

$ErrorActionPreference = 'Stop'
$Root = 'F:\soft\00selfmade\fluxphrase'
$Src = Join-Path $Root 'tools\update-site-manifest.ps1'
$Installer = Join-Path $Root 'release\FluxPhrase-1.4.0-setup.exe'
$Notes = Join-Path $Root 'docs\release-notes-v1.4.0.md'
$Work = Join-Path $env:TEMP ('fp-manifest-assert-' + (Get-Date -Format 'yyyyMMddHHmmss'))
$ToolsDir = Join-Path $Work 'tools'
$Fail = 0

function Say([string]$m) { Write-Host $m }

New-Item -ItemType Directory -Path $ToolsDir | Out-Null
Say ("WORK=" + $Work)
Say ("SOURCE_BYTES=" + (Get-Item -LiteralPath $Src).Length)

function Run-Script([string]$ScriptPath, [string]$Tag) {
  $stdout = Join-Path $Work ($Tag + '.stdout.txt')
  $stderr = Join-Path $Work ($Tag + '.stderr.txt')
  $p = Start-Process -FilePath 'powershell' -ArgumentList @(
      '-ExecutionPolicy', 'Bypass', '-File', $ScriptPath,
      '-Version', '1.4.0', '-Installer', $Installer, '-NotesPath', $Notes
    ) -WorkingDirectory $Work -Wait -PassThru -NoNewWindow `
      -RedirectStandardOutput $stdout -RedirectStandardError $stderr
  Say ($Tag + '_EXIT=' + $p.ExitCode)
  if (Test-Path -LiteralPath $stdout) {
    Get-Content -LiteralPath $stdout | ForEach-Object { Say ($Tag + '_OUT|' + $_) }
  }
  if (Test-Path -LiteralPath $stderr) {
    Get-Content -LiteralPath $stderr | ForEach-Object { Say ($Tag + '_ERR|' + $_) }
  }
  return $p.ExitCode
}

# --- case 1: positive ---
$good = Join-Path $ToolsDir 'update-site-manifest.ps1'
Copy-Item -LiteralPath $Src -Destination $good -Force
$code1 = Run-Script $good 'CASE1'
if ($code1 -ne 0) { Say 'CASE1_FAIL (unexpected non-zero exit)'; $Fail = 1 } else { Say 'CASE1_PASS' }
$manifest = Join-Path $Work 'site\fluxphrase\version.json'
if (Test-Path -LiteralPath $manifest) {
  $j = Get-Content -LiteralPath $manifest -Raw -Encoding UTF8 | ConvertFrom-Json
  $u = [string]$j.platforms.'windows-x86_64'.url
  Say ("CASE1_URL=" + $u)
  if ($u -notmatch '\.exe\?v=[0-9a-f]{12}$') { Say 'CASE1_FAIL (url shape)'; $Fail = 1 }
} else {
  Say 'CASE1_FAIL (no manifest written)'
  $Fail = 1
}

# --- case 2: negative (historical bug re-injected) ---
$buggy = Join-Path $ToolsDir 'update-site-manifest-buggy.ps1'
$text = Get-Content -LiteralPath $Src -Raw
$patched = $text.Replace('$siteUrl/${expectedName}?v=$cacheTag', '$siteUrl/$expectedName?v=$cacheTag')
if ($patched -eq $text) { Say 'CASE2_FAIL (patch did not apply)'; $Fail = 1 }
[IO.File]::WriteAllText($buggy, $patched, [Text.UTF8Encoding]::new($false))
$code2 = Run-Script $buggy 'CASE2'
$errFile = Join-Path $Work 'CASE2.stderr.txt'
$errText = ''
if (Test-Path -LiteralPath $errFile) { $errText = (Get-Content -LiteralPath $errFile -Raw) }
if ($code2 -eq 0) {
  Say 'CASE2_FAIL (broken URL was accepted)'
  $Fail = 1
} elseif ($errText -notmatch 'must point at an \.exe file') {
  Say 'CASE2_FAIL (rejected for the wrong reason)'
  $Fail = 1
} else {
  Say 'CASE2_PASS'
}

if ($Fail -eq 0) { Say 'ALL_PASS'; exit 0 }
Say 'ALL_FAIL'
exit 1
