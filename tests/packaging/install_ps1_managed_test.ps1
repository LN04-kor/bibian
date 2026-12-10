param([string]$Installer, [string]$Bbnc, [string]$Work)
$ErrorActionPreference = 'Stop'
if (Test-Path -LiteralPath $Work) { Remove-Item -LiteralPath $Work -Recurse -Force }
$asset = 'bbnc-windows-x64.exe'
$sum = (Get-FileHash -Algorithm SHA256 -LiteralPath $Bbnc).Hash
$env:BIBIAN_PREFIX = Join-Path $Work 'managed prefix'
$env:BIBIAN_BASE_URL = ([Uri](Join-Path $Work 'rel')).AbsoluteUri
foreach ($version in @('0.0.0-test', '0.0.1-test', '0.0.1-test')) {
    $env:BIBIAN_VERSION = $version
    $release = Join-Path $Work "rel\$version"
    New-Item -ItemType Directory -Path $release -Force | Out-Null
    Copy-Item -LiteralPath $Bbnc -Destination (Join-Path $release $asset)
    "$sum  $asset" | Set-Content -Encoding ascii (Join-Path $release 'SHA256SUMS')
    powershell -NoProfile -ExecutionPolicy Bypass -File $Installer -Managed
    if ($LASTEXITCODE -ne 0) { throw "managed install failed for $version" }
}
if (Test-Path (Join-Path $env:BIBIAN_PREFIX 'bin\bbnc.exe')) { throw 'default binary installed' }
$versions = @(& $Bbnc toolchain list)
if ($LASTEXITCODE -ne 0 -or ($versions -join ',') -cne '0.0.0-test,0.0.1-test') { throw "unexpected list $versions" }
$exe = Join-Path $env:BIBIAN_PREFIX 'versions\0.0.1-test\bin\bbnc.exe'
(('0' * 64) + "  $asset") | Set-Content -Encoding ascii (Join-Path $release 'SHA256SUMS')
powershell -NoProfile -ExecutionPolicy Bypass -File $Installer -Managed
if ($LASTEXITCODE -ne 1 -or (Get-FileHash -Algorithm SHA256 -LiteralPath $exe).Hash -ne $sum) {
    throw 'checksum failure did not preserve the existing managed binary'
}
$env:BIBIAN_VERSION = '../escape'
powershell -NoProfile -ExecutionPolicy Bypass -File $Installer -Managed
if ($LASTEXITCODE -ne 1) { throw 'invalid version accepted' }
