# bibian installer script (Windows PowerShell 5.1 or later)
#
#   irm https://raw.githubusercontent.com/LN04-kor/bibian/release/install.ps1 | iex
#
# Downloads bbnc-windows-x64.exe, checks it against SHA256SUMS, puts it in <Prefix>\bin\bbnc.exe
# and hands the rest (user PATH, C compiler check and install, smoke test) to 'bbnc setup'.
# ARM64 Windows also gets the x64 build (runs under emulation).
#
# As a file:      powershell -ExecutionPolicy Bypass -File install.ps1 [-Prefix <dir>] [-Yes] [-Managed]
# With irm | iex: use environment variables BIBIAN_PREFIX, BIBIAN_VERSION, BIBIAN_YES=1, BIBIAN_MANAGED=1
# For tests:      BIBIAN_BASE_URL, BIBIAN_LATEST_URL
# This file is ASCII only: Windows PowerShell 5.1 misreads UTF-8 files without a BOM.
param(
    [string]$Prefix = '',
    [switch]$Yes,
    [switch]$Managed
)

# Download $url to $out. file:// URLs (local mirrors, tests) are copied: PS 5.1 Invoke-WebRequest cannot read them.
function Get-BibianFile([string]$url, [string]$out) {
    $uri = [Uri]$url
    if ($uri.IsFile) { Copy-Item -LiteralPath $uri.LocalPath -Destination $out -ErrorAction Stop }
    else { Invoke-WebRequest -UseBasicParsing $url -OutFile $out }
}

function Install-Bibian([string]$Prefix, [bool]$Yes, [bool]$Managed) {
    $ErrorActionPreference = 'Stop'
    $ProgressPreference = 'SilentlyContinue'   # the progress bar makes Invoke-WebRequest very slow on PS 5.1
    [Net.ServicePointManager]::SecurityProtocol = [Net.ServicePointManager]::SecurityProtocol -bor [Net.SecurityProtocolType]::Tls12

    $repoRaw = 'https://raw.githubusercontent.com/LN04-kor/bibian/release'
    $baseUrl = if ($env:BIBIAN_BASE_URL) { $env:BIBIAN_BASE_URL } else { 'https://github.com/LN04-kor/bibian/releases/download' }
    $latestUrl = if ($env:BIBIAN_LATEST_URL) { $env:BIBIAN_LATEST_URL } else { "$repoRaw/LATEST" }
    if (-not $Prefix) { $Prefix = $env:BIBIAN_PREFIX }
    if (-not $Prefix) { $Prefix = Join-Path $env:LOCALAPPDATA 'Programs\bibian' }
    if ($env:BIBIAN_YES -eq '1') { $Yes = $true }
    if ($env:BIBIAN_MANAGED -eq '1') { $Managed = $true }
    $asset = 'bbnc-windows-x64.exe'

    $tmp = Join-Path ([IO.Path]::GetTempPath()) ('bibian-' + [Guid]::NewGuid().ToString('N'))
    New-Item -ItemType Directory -Path $tmp | Out-Null
    try {
        $version = $env:BIBIAN_VERSION
        if (-not $version) {
            $latestTmp = Join-Path $tmp 'LATEST'
            try { Get-BibianFile $latestUrl $latestTmp }
            catch { Write-Host "error: cannot read the latest version from $latestUrl ($($_.Exception.Message))"; return 1 }
            $version = ([IO.File]::ReadAllText($latestTmp)).Trim()
            if (-not $version) { Write-Host "error: the latest version file is empty ($latestUrl)"; return 1 }
        }

        if ($Managed) {
            if ($version -cnotmatch '\A[0-9][0-9A-Za-z.-]*\z' -or $version.EndsWith('.')) {
                Write-Host "error: invalid managed version '$version'"
                return 1
            }
            $Prefix = Join-Path (Join-Path $Prefix 'versions') $version
        }

        Write-Host "downloading bibian $version ($asset)"
        $exeTmp = Join-Path $tmp 'bbnc.exe'
        $sumsTmp = Join-Path $tmp 'SHA256SUMS'
        try { Get-BibianFile "$baseUrl/$version/$asset" $exeTmp }
        catch { Write-Host "error: cannot download $baseUrl/$version/$asset (is '$version' a released version? $($_.Exception.Message))"; return 1 }
        try { Get-BibianFile "$baseUrl/$version/SHA256SUMS" $sumsTmp }
        catch { Write-Host "error: cannot download $baseUrl/$version/SHA256SUMS ($($_.Exception.Message))"; return 1 }

        $want = $null
        foreach ($line in Get-Content $sumsTmp) {
            $parts = $line.Trim() -split '\s+'
            if ($parts.Count -eq 2 -and ($parts[1] -eq $asset -or $parts[1] -eq "*$asset")) { $want = $parts[0].ToLower() }
        }
        if (-not $want) { Write-Host "error: SHA256SUMS has no checksum for $asset"; return 1 }
        $got = (Get-FileHash -Algorithm SHA256 $exeTmp).Hash.ToLower()
        if ($want -ne $got) {
            Write-Host "error: checksum mismatch for $asset (download damaged or tampered); nothing was installed"
            return 1
        }

        $bin = Join-Path $Prefix 'bin'
        New-Item -ItemType Directory -Force -Path $bin | Out-Null
        $exe = Join-Path $bin 'bbnc.exe'
        if ($Managed) {
            $staged = Join-Path $bin ('.bbnc-' + [Guid]::NewGuid().ToString('N'))
            try {
                Copy-Item -LiteralPath $exeTmp -Destination $staged
                if ([IO.File]::Exists($exe)) { [IO.File]::Replace($staged, $exe, [NullString]::Value) }
                else { [IO.File]::Move($staged, $exe) }
            }
            finally {
                Remove-Item -LiteralPath $staged -Force -ErrorAction SilentlyContinue
            }
            Write-Host "installed $exe"
            return 0
        }
        Move-Item -Force $exeTmp $exe
        Write-Host "installed $exe"

        $setupArgs = @('setup', '--prefix', $Prefix)
        if ($Yes) { $setupArgs += '-y' }
        # Out-Host: setup's output must reach the screen, not become this function's return value
        & $exe @setupArgs | Out-Host
        return $LASTEXITCODE
    }
    finally {
        Remove-Item -Recurse -Force $tmp -ErrorAction SilentlyContinue
    }
}

$code = Install-Bibian $Prefix $Yes.IsPresent $Managed.IsPresent
# Under irm | iex, exit would close the user's PowerShell window: exit only when run as a file.
if ($MyInvocation.MyCommand.Path) { exit $code }
elseif ($code -ne 0) { Write-Host "bibian setup did not finish (exit $code)." }
