# bibian 설치 스크립트 (Windows PowerShell 5.1 이상)
#
#   irm https://raw.githubusercontent.com/LN04-kor/bibian/release/install.ps1 | iex
#
# 하는 일: bbnc-windows-x64.exe를 받아 SHA256SUMS로 확인하고 <Prefix>\bin\bbnc.exe에 둔 뒤
# 'bbnc setup'에 나머지(사용자 PATH, C 컴파일러 확인, 동작 확인)를 맡긴다.
# ARM64 Windows도 x64 판을 받는다 (에뮬레이션으로 실행).
#
# 파일로 받아 실행할 때:  powershell -ExecutionPolicy Bypass -File install.ps1 [-Prefix <폴더>] [-Yes]
# irm | iex 로 실행할 때는 환경 변수로: BIBIAN_PREFIX, BIBIAN_VERSION, BIBIAN_YES=1
# 시험용: BIBIAN_BASE_URL, BIBIAN_LATEST_URL
param(
    [string]$Prefix = '',
    [switch]$Yes
)

function Install-Bibian([string]$Prefix, [bool]$Yes) {
    $ErrorActionPreference = 'Stop'
    $ProgressPreference = 'SilentlyContinue'   # Invoke-WebRequest 진행 표시는 PS 5.1에서 매우 느리다
    [Net.ServicePointManager]::SecurityProtocol = [Net.ServicePointManager]::SecurityProtocol -bor [Net.SecurityProtocolType]::Tls12

    $repoRaw = 'https://raw.githubusercontent.com/LN04-kor/bibian/release'
    $baseUrl = if ($env:BIBIAN_BASE_URL) { $env:BIBIAN_BASE_URL } else { 'https://github.com/LN04-kor/bibian/releases/download' }
    $latestUrl = if ($env:BIBIAN_LATEST_URL) { $env:BIBIAN_LATEST_URL } else { "$repoRaw/LATEST" }
    if (-not $Prefix) { $Prefix = $env:BIBIAN_PREFIX }
    if (-not $Prefix) { $Prefix = Join-Path $env:LOCALAPPDATA 'Programs\bibian' }
    if ($env:BIBIAN_YES -eq '1') { $Yes = $true }
    $asset = 'bbnc-windows-x64.exe'

    $tmp = Join-Path ([IO.Path]::GetTempPath()) ('bibian-' + [Guid]::NewGuid().ToString('N'))
    New-Item -ItemType Directory -Path $tmp | Out-Null
    try {
        $version = $env:BIBIAN_VERSION
        if (-not $version) {
            try { $version = (Invoke-WebRequest -UseBasicParsing $latestUrl).Content }
            catch { Write-Host "error: cannot read the latest version from $latestUrl"; return 1 }
            if ($version -is [byte[]]) { $version = [Text.Encoding]::UTF8.GetString($version) }
            $version = $version.Trim()
            if (-not $version) { Write-Host "error: the latest version file is empty ($latestUrl)"; return 1 }
        }

        Write-Host "downloading bibian $version ($asset)"
        $exeTmp = Join-Path $tmp 'bbnc.exe'
        $sumsTmp = Join-Path $tmp 'SHA256SUMS'
        try { Invoke-WebRequest -UseBasicParsing "$baseUrl/$version/$asset" -OutFile $exeTmp }
        catch { Write-Host "error: cannot download $baseUrl/$version/$asset (is '$version' a released version?)"; return 1 }
        try { Invoke-WebRequest -UseBasicParsing "$baseUrl/$version/SHA256SUMS" -OutFile $sumsTmp }
        catch { Write-Host "error: cannot download $baseUrl/$version/SHA256SUMS"; return 1 }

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
        Move-Item -Force $exeTmp $exe
        Write-Host "installed $exe"

        $setupArgs = @('setup', '--prefix', $Prefix)
        if ($Yes) { $setupArgs += '-y' }
        & $exe @setupArgs
        return $LASTEXITCODE
    }
    finally {
        Remove-Item -Recurse -Force $tmp -ErrorAction SilentlyContinue
    }
}

$code = Install-Bibian $Prefix $Yes.IsPresent
# irm | iex 로 실행했을 때 exit는 사용자의 PowerShell 창을 닫으므로, 파일로 실행했을 때만 exit 한다.
if ($MyInvocation.MyCommand.Path) { exit $code }
elseif ($code -ne 0) { Write-Host "bibian setup did not finish (exit $code)." }
