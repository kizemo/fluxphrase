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
if ($check.version -ne $Version -or $check.sha256 -ne $hash -or $check.platforms.$platformKey.url -ne $installerUrl) {
  throw 'Manifest readback mismatch'
}
"MANIFEST=$manifestPath"
"INSTALLER=$siteInstaller"
"BYTES=$((Get-Item -LiteralPath $siteInstaller).Length)"
"SHA256=$hash"
"HISTORY=$($check.history.Count)"
