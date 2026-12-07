# 构建 Release|x64 并运行 phrase-core 测试。退出码 0 = 全绿。
param([string]$Configuration = 'Release')
$ErrorActionPreference = 'Stop'
$repoRoot = Split-Path -Parent $PSScriptRoot
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
if (-not (Test-Path $vswhere)) { Write-Host 'BLOCKED: vswhere not found'; exit 2 }
$vsPath = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vsPath) { Write-Host 'BLOCKED: no VS with C++ x64 tools'; exit 2 }
$msbuild = Join-Path $vsPath 'MSBuild\Current\Bin\MSBuild.exe'
if (-not (Test-Path $msbuild)) { Write-Host "BLOCKED: MSBuild not found at $msbuild"; exit 2 }
& $msbuild (Join-Path $repoRoot 'flux-phrase.sln') /p:Configuration=$Configuration /p:Platform=x64 /m /nologo /v:m
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
$exe = Join-Path $repoRoot "build\$Configuration\phrase-core-tests.exe"
& $exe (Join-Path $repoRoot 'test\fixtures')
if ($LASTEXITCODE -ne 0) { Write-Host "PHRASE-CORE TESTS FAILED ($LASTEXITCODE)"; exit $LASTEXITCODE }
$tsExe = Join-Path $repoRoot "build\$Configuration\text-sender-tests.exe"
& $tsExe
if ($LASTEXITCODE -ne 0) { Write-Host "TEXT-SENDER TESTS FAILED ($LASTEXITCODE)"; exit $LASTEXITCODE }
$app = Join-Path $repoRoot "build\$Configuration\FluxPhrase.exe"
Write-Host "APP: $app (exists=$(Test-Path $app))"
exit 0