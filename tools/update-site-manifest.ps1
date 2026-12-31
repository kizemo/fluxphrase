# Update the FluxPhrase site manifest and copy the matching installer.
# The manifest sha256 always comes from the exact bytes copied to the site directory.
param(
  [Parameter(Mandatory = $true)]
  [ValidatePattern('^\d+\.\d+\.\d+$')]
  [string]$Version,
  [Parameter(Mandatory = $true)]
  [string]$Installer,
  [Parameter(Mandatory = $true)]
  [string]$NotesPath
)
$ErrorActionPreference = 'Stop'
$repoRoot = Split-Path -Parent $PSScriptRoot
$siteDir = Join-Path $repoRoot 'site\fluxphrase'
$siteUrl = 'https://www.aiec.fun/fluxphrase'
$platformKey = 'windows-x86_64'
$installerPath = [IO.Path]::GetFullPath($Installer)
$notesFullPath = [IO.Path]::GetFullPath($NotesPath)
if (-not (Test-Path -LiteralPath $installerPath -PathType Leaf)) { throw "Installer not found: $installerPath" }
if (-not (Test-Path -LiteralPath $notesFullPath -PathType Leaf)) { throw "Notes file not found: $notesFullPath" }
$expectedName = "FluxPhrase-$Version-setup.exe"
if ([IO.Path]::GetFileName($installerPath) -ne $expectedName) {
  throw "Installer name must be $expectedName"
}
[void][IO.Directory]::CreateDirectory($siteDir)
$manifestPath = Join-Path $siteDir 'version.json'
$manifest = $null
if (Test-Path -LiteralPath $manifestPath) {
  $manifest = Get-Content -LiteralPath $manifestPath -Raw -Encoding UTF8 | ConvertFrom-Json
}
if ($null -eq $manifest) {
  $manifest = [pscustomobject]@{
    version = $Version
    notes = ''
    pub_date = $null
    sha256 = ''
    release_url = "$siteUrl/"
    platforms = [pscustomobject]@{}
    history = @()
  }
}
$history = @()
if ($null -ne $manifest.history) { $history = @($manifest.history) }
if ($manifest.version -and $manifest.version -ne $Version) {
  $oldVersion = [string]$manifest.version
  $history = @($history | Where-Object { $_.version -ne $oldVersion })
  $oldUrl = $null
  if ($manifest.platforms -and $manifest.platforms.$platformKey) {
    $oldUrl = $manifest.platforms.$platformKey.url
  }
  $entry = [pscustomobject]@{
    version = $oldVersion
    notes = [string]$manifest.notes
    pub_date = $manifest.pub_date
    url = $oldUrl
    sha256 = $manifest.sha256
  }
  $history = @($entry) + $history
}
$history = @($history | Select-Object -First 20)
$hash = (Get-FileHash -LiteralPath $installerPath -Algorithm SHA256).Hash.ToLowerInvariant()
# The CDN caches static files (max-age=7200). The app appends ?ts= to the manifest URL,
# but it downloads the installer from the URL stored here, so a stale cached installer
# would fail the SHA-256 check. Bind the URL to the installer content with a short hash
# tag: the cache key changes whenever the installer changes.
$cacheTag = $hash.Substring(0, 12)
$installerUrl = "$siteUrl/${expectedName}?v=$cacheTag"
$notes = [IO.File]::ReadAllText($notesFullPath).Trim()
$platforms = [pscustomobject]@{
  'windows-x86_64' = [pscustomobject]@{
    url = $installerUrl
    signature = ''
  }
}
$output = [ordered]@{
  version = $Version
  notes = $notes
  pub_date = (Get-Date).ToUniversalTime().ToString('yyyy-MM-ddTHH:mm:ssZ')
  sha256 = $hash
  release_url = "$siteUrl/"
  platforms = $platforms
  history = $history
}
$json = ($output | ConvertTo-Json -Depth 8) + "`n"
[IO.File]::WriteAllText($manifestPath, $json, [Text.UTF8Encoding]::new($false))
$siteInstaller = Join-Path $siteDir $expectedName
Copy-Item -LiteralPath $installerPath -Destination $siteInstaller -Force
$copiedHash = (Get-FileHash -LiteralPath $siteInstaller -Algorithm SHA256).Hash.ToLowerInvariant()
if ($copiedHash -ne $hash) { throw 'Copied installer hash mismatch' }
$check = Get-Content -LiteralPath $manifestPath -Raw -Encoding UTF8 | ConvertFrom-Json
if ($check.version -ne $Version -or $check.sha256 -ne $hash) {
  throw 'Manifest readback mismatch'
}
$checkUrl = [string]$check.platforms.$platformKey.url
if ($checkUrl -ne $installerUrl) {
  throw "Manifest readback mismatch: expected '$installerUrl' got '$checkUrl'"
}
# Independent structural assertions. The comparison above only proves that the file on
# disk still holds the string this script just built; it cannot catch a malformed URL.
# These checks are derived from the expected file name and the site root only, so they
# fail on a broken URL. Historical failure: PowerShell treats '?' as a valid variable
# name character, so "$siteUrl/$expectedName?v=..." expanded $expectedName?v to an
# undefined variable and produced ".../fluxphrase/=f52c4625be25" (a 404 URL).
$checkUrlPath = ($checkUrl -split '\?', 2)[0]
$checkUrlQuery = if ($checkUrl.Contains('?')) { ($checkUrl -split '\?', 2)[1] } else { '' }
if (-not $checkUrlPath.EndsWith('.exe', [StringComparison]::OrdinalIgnoreCase)) {
  throw "Installer URL must point at an .exe file: $checkUrlPath"
}
if (-not $checkUrlPath.EndsWith("/$expectedName", [StringComparison]::Ordinal)) {
  throw "Installer URL must end with ${expectedName}: $checkUrlPath"
}
if (-not $checkUrlPath.StartsWith("$siteUrl/", [StringComparison]::Ordinal)) {
  throw "Installer URL must live under ${siteUrl}: $checkUrlPath"
}
if ($checkUrlQuery -notmatch '^v=[0-9a-f]{12}$') {
  throw "Installer URL must carry a 12 hex content tag: $checkUrl"
}
"MANIFEST=$manifestPath"
"INSTALLER=$siteInstaller"
"BYTES=$((Get-Item -LiteralPath $siteInstaller).Length)"
"SHA256=$hash"
"HISTORY=$($check.history.Count)"
