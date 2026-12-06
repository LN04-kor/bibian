# bibian 개발 도구 (Windows PowerShell 5.1 이상, PowerShell 7)
# Linux, macOS, MSYS2 UCRT64 터미널에서는 tools/dev.sh 를 쓴다. (pwsh로 실행하면 dev.sh로 넘긴다)
#
#   powershell -ExecutionPolicy Bypass -File tools\dev.ps1 env
#   powershell -ExecutionPolicy Bypass -File tools\dev.ps1 setup [-Check] [-Yes] [-NoVerify] [-WithClang]
#   powershell -ExecutionPolicy Bypass -File tools\dev.ps1 build  [프리셋]      (기본: debug)
#   powershell -ExecutionPolicy Bypass -File tools\dev.ps1 test   [프리셋] [ctest 인자...]
#   powershell -ExecutionPolicy Bypass -File tools\dev.ps1 golden [프리셋]
#   powershell -ExecutionPolicy Bypass -File tools\dev.ps1 clean
#   powershell -ExecutionPolicy Bypass -File tools\dev.ps1 install [폴더]   (기본: %LOCALAPPDATA%\Programs\bibian)
#   powershell -ExecutionPolicy Bypass -File tools\dev.ps1 uninstall [폴더]
#   powershell -ExecutionPolicy Bypass -File tools\dev.ps1 package   배포 묶음 dist\bibian-<버전>-windows-x64.zip
#     install은 release로 빌드한 bbnc로 'bbnc self install'을 실행한다 (사용자 PATH, 필요하면 BBN_CC).
#     uninstall은 'bbnc self uninstall' (설치가 바꾼 것만 되돌린다).
#
# 도구 체인: MSYS2 UCRT64의 gcc, CMake, Ninja (+ 선택 clang). Git, Node.js 18+는 winget으로.
# setup은 빠진 것을 모두 모아 한 번 확인받고 설치한다. 이미 있는 것은 건드리지 않는다.
# 이 스크립트를 쓰는 동안에는 UCRT64 bin을 현재 창의 PATH 앞에 자동으로 붙인다.
# 종료 코드: 0 성공, 1 실패 또는 빠진 도구, 2 잘못된 인자

param(
    [Parameter(Position = 0)][string]$Command = 'help',
    [Parameter(Position = 1)][string]$Preset = '',
    [switch]$Check,
    [switch]$Yes,
    [switch]$NoVerify,
    [switch]$WithClang,
    [Parameter(ValueFromRemainingArguments = $true)][string[]]$Rest
)
$ErrorActionPreference = 'Stop'
$DefaultInstall = if ($env:LOCALAPPDATA) { Join-Path $env:LOCALAPPDATA 'Programs\bibian' } else { '' }
$InstallDir = if ($Preset -and $Command -in @('install', 'uninstall')) { $Preset } else { $DefaultInstall }
if (-not $Preset -or $Command -in @('install', 'uninstall')) { $Preset = 'debug' }
$Root = Split-Path -Parent $PSScriptRoot

# ---------- Windows가 아니면 dev.sh로 넘긴다 ----------
if ($env:OS -ne 'Windows_NT') {
    $shArgs = @("$Root/tools/dev.sh", $Command)
    if ($Command -eq 'setup') {
        if ($Check) { $shArgs += '--check' }
        if ($Yes) { $shArgs += '--yes' }
        if ($NoVerify) { $shArgs += '--no-verify' }
        if ($WithClang) { $shArgs += '--with-clang' }
    } elseif ($Command -in @('install', 'uninstall')) {
        if ($InstallDir) { $shArgs += $InstallDir }
    } elseif ($Command -in @('build', 'test', 'golden')) {
        $shArgs += $Preset
        if ($Rest) { $shArgs += $Rest }
    }
    & sh @shArgs
    exit $LASTEXITCODE
}

# ---------- 환경 ----------
$Msys = if ($env:MSYS2_ROOT) { $env:MSYS2_ROOT } else { 'C:\msys64' }
$UcrtBin = Join-Path $Msys 'ucrt64\bin'
$MsysBash = Join-Path $Msys 'usr\bin\bash.exe'

function Update-SessionPath {
    $machine = [Environment]::GetEnvironmentVariable('Path', 'Machine')
    $user = [Environment]::GetEnvironmentVariable('Path', 'User')
    $env:Path = "$machine;$user"
    if ((Test-Path $UcrtBin) -and -not (($env:Path -split ';') | Where-Object { $_.TrimEnd('\') -ieq $UcrtBin })) {
        $env:Path = "$UcrtBin;$env:Path"
    }
}

function Test-Cmd([string]$name) { [bool](Get-Command $name -ErrorAction SilentlyContinue) }

function Test-VersionAtLeast([string]$text, [string]$min) {
    if ($text -match '(\d+)\.(\d+)(?:\.(\d+))?') {
        $v = [version]("{0}.{1}.{2}" -f $Matches[1], $Matches[2], $(if ($Matches[3]) { $Matches[3] } else { 0 }))
        return ($v -ge [version]$min)
    }
    return $false
}

function Write-Item([string]$state, [string]$text) { Write-Host ("  [{0}] {1}" -f $state, $text) }

Update-SessionPath

# ---------- 검사 ----------
# 결과: $script:Actions (설치 작업 목록), $script:Missing (이름 목록)
function Invoke-Inspect {
    $script:Actions = @()
    $script:Missing = @()
    $script:PacmanPkgs = @()
    $script:WingetIds = @()
    $script:AddUserPath = $false

    $hasMsys = Test-Path $MsysBash
    if ($hasMsys) { Write-Item '있음' "MSYS2: $Msys" }
    else { Write-Item '없음' "MSYS2 ($Msys)"; $script:Missing += 'MSYS2'; $script:WingetIds += 'MSYS2.MSYS2' }

    $ucrtTools = [ordered]@{ 'gcc.exe' = 'gcc'; 'cmake.exe' = 'cmake'; 'ninja.exe' = 'ninja' }
    if ($WithClang) { $ucrtTools['clang.exe'] = 'clang' }
    foreach ($exe in $ucrtTools.Keys) {
        $p = Join-Path $UcrtBin $exe
        if (Test-Path $p) {
            $ver = (& $p --version 2>$null | Select-Object -First 1)
            if ($exe -eq 'cmake.exe' -and -not (Test-VersionAtLeast $ver '3.21')) {
                Write-Item '낡음' "$ver (3.21 이상 필요)"; $script:Missing += 'cmake'
                $script:PacmanPkgs += 'mingw-w64-ucrt-x86_64-cmake'
            } else { Write-Item '있음' "$exe $ver" }
        } else {
            Write-Item '없음' "UCRT64 $exe"; $script:Missing += $ucrtTools[$exe]
            $script:PacmanPkgs += "mingw-w64-ucrt-x86_64-$($ucrtTools[$exe])"
        }
    }
    if (-not $WithClang -and -not (Test-Path (Join-Path $UcrtBin 'clang.exe'))) {
        Write-Item '선택' "clang 없음: clang으로도 빌드해 보려면 'setup -WithClang'"
    }

    if (Test-Cmd git) { Write-Item '있음' (git --version) }
    else { Write-Item '없음' 'Git'; $script:Missing += 'git'; $script:WingetIds += 'Git.Git' }

    if ((Test-Cmd node) -and (Test-Cmd npm)) {
        $nv = (node --version)
        if (Test-VersionAtLeast $nv '18.0') { Write-Item '있음' "Node.js $nv" }
        else { Write-Item '낡음' "Node.js $nv (18 이상 필요)"; $script:Missing += 'node'; $script:WingetIds += 'OpenJS.NodeJS.LTS' }
    } else {
        Write-Item '없음' 'Node.js 18 이상과 npm (VS Code 확장)'; $script:Missing += 'node'; $script:WingetIds += 'OpenJS.NodeJS.LTS'
    }

    $userPath = [Environment]::GetEnvironmentVariable('Path', 'User')
    $inUserPath = ($userPath -split ';') | Where-Object { $_.TrimEnd('\') -ieq $UcrtBin }
    if ($inUserPath) { Write-Item '있음' "사용자 PATH에 $UcrtBin" }
    else {
        Write-Item '없음' "사용자 PATH에 $UcrtBin (VS Code와 새 터미널에서 gcc를 찾으려면 필요)"
        $script:AddUserPath = $true
    }
}

function Invoke-Setup {
    Write-Host "bibian 개발 환경 검사 (Windows, PowerShell $($PSVersionTable.PSVersion))"
    Invoke-Inspect
    $todo = ($script:WingetIds.Count + $script:PacmanPkgs.Count) -gt 0 -or $script:AddUserPath
    if ($todo) {
        if ($Check) { Write-Host "빠진 항목: $($script:Missing -join ', ')$(if ($script:AddUserPath) { ' PATH' })"; exit 1 }

        $hasWinget = Test-Cmd winget
        Write-Host '설치 계획:'
        foreach ($id in $script:WingetIds) {
            if ($hasWinget) { Write-Host "  winget install --id $id -e" }
            else { Write-Host "  (winget 없음) $id 를 직접 설치하세요: MSYS2 https://www.msys2.org, Git https://git-scm.com, Node.js https://nodejs.org" }
        }
        if ($script:PacmanPkgs.Count -gt 0) { Write-Host "  UCRT64: pacman -S --needed --noconfirm $($script:PacmanPkgs -join ' ')" }
        if ($script:AddUserPath) { Write-Host "  사용자 PATH 앞에 $UcrtBin 추가" }
        if (-not $hasWinget -and $script:WingetIds.Count -gt 0) { Write-Host '직접 설치할 항목을 설치한 뒤 다시 실행하세요.'; exit 1 }

        if (-not $Yes) {
            $a = Read-Host '이대로 진행할까요? [y/N]'
            if ($a -ne 'y' -and $a -ne 'Y') { Write-Host '설치하지 않았습니다.'; exit 1 }
        }

        foreach ($id in $script:WingetIds) {
            winget install --id $id -e --accept-source-agreements --accept-package-agreements
            if ($LASTEXITCODE -ne 0) { Write-Host "winget 설치 실패: $id (코드 $LASTEXITCODE)"; exit 1 }
        }
        Update-SessionPath

        if ($script:PacmanPkgs.Count -gt 0) {
            if (-not (Test-Path $MsysBash)) { Write-Host "MSYS2를 찾지 못했습니다 ($Msys). 다른 경로라면 MSYS2_ROOT를 지정하세요."; exit 1 }
            $env:MSYSTEM = 'UCRT64'; $env:CHERE_INVOKING = '1'
            & $MsysBash -lc "pacman -S --needed --noconfirm $($script:PacmanPkgs -join ' ')"
            if ($LASTEXITCODE -ne 0) {
                Write-Host "pacman 설치 실패 (코드 $LASTEXITCODE). MSYS2를 처음 설치했다면 UCRT64 터미널에서 'pacman -Syu'를 먼저 실행한 뒤 다시 시도하세요."
                exit 1
            }
        }

        if ($script:AddUserPath) {
            $userPath = [Environment]::GetEnvironmentVariable('Path', 'User')
            $newPath = if ($userPath) { "$UcrtBin;$userPath" } else { $UcrtBin }
            [Environment]::SetEnvironmentVariable('Path', $newPath, 'User')
            Write-Host "사용자 PATH에 $UcrtBin 을 추가했습니다. VS Code는 다시 열어야 적용됩니다."
        }
        Update-SessionPath
        Write-Host '다시 검사합니다.'
        Invoke-Inspect
        if (($script:WingetIds.Count + $script:PacmanPkgs.Count) -gt 0) {
            Write-Host "아직 빠진 항목: $($script:Missing -join ', '). 새 PowerShell 창에서 다시 실행해 보세요."; exit 1
        }
    }
    Write-Host '도구 준비 완료.'
    if (-not $Check -and -not $NoVerify) {
        Write-Host '검증: debug 프리셋으로 구성, 빌드, 테스트'
        Invoke-Test 'debug' @()
        Write-Host '검증 완료. 개발을 시작할 수 있습니다.'
    }
}

function Invoke-Build([string]$p) {
    Push-Location $Root
    try {
        cmake --preset $p | Out-Null
        if ($LASTEXITCODE -ne 0) { Write-Host "구성 실패 (cmake --preset $p)"; exit 1 }
        cmake --build --preset $p
        if ($LASTEXITCODE -ne 0) { exit 1 }
    } finally { Pop-Location }
}

function Invoke-Test([string]$p, [string[]]$extra) {
    Invoke-Build $p
    Push-Location $Root
    try {
        ctest --preset $p @extra
        if ($LASTEXITCODE -ne 0) { exit 1 }
    } finally { Pop-Location }
}

function Invoke-Install([string]$dir) {
    Invoke-Build 'release'
    $exe = Join-Path $Root 'build\release\bbnc.exe'
    if ($dir) { & $exe self install --prefix $dir } else { & $exe self install }
    if ($LASTEXITCODE -ne 0) { exit 1 }
}

function Invoke-Uninstall([string]$dir) {
    $exe = Join-Path $Root 'build\release\bbnc.exe'
    if (-not (Test-Path $exe)) { Invoke-Build 'release' }
    if ($dir) { & $exe self uninstall --prefix $dir } else { & $exe self uninstall }
    if ($LASTEXITCODE -ne 0) { exit 1 }
}

function Invoke-Package {
    Invoke-Test 'release' @()
    $ver = ((& (Join-Path $Root 'build\release\bbnc.exe') version) -replace '^bbnc ', '')
    $name = "bibian-$ver-windows-x64"
    $dist = Join-Path $Root 'dist'
    $dir = Join-Path $dist $name
    Remove-Item -Recurse -Force $dir -ErrorAction SilentlyContinue
    New-Item -ItemType Directory -Force -Path (Join-Path $dir 'bin\windows-x64'), (Join-Path $dir 'examples') | Out-Null
    $binary = Join-Path $dir 'bin\windows-x64\bbnc.exe'
    Copy-Item (Join-Path $Root 'build\release\bbnc.exe') $binary
    & (Join-Path $UcrtBin 'strip.exe') $binary
    if ($LASTEXITCODE -ne 0) { exit 1 }
    Copy-Item (Join-Path $Root 'packaging\README.md') $dir
    Copy-Item (Join-Path $Root 'examples\*.bbn'), (Join-Path $Root 'examples\input.txt') (Join-Path $dir 'examples')
    $zip = Join-Path $dist "$name.zip"
    Remove-Item -Force $zip -ErrorAction SilentlyContinue
    Compress-Archive -Path $dir -DestinationPath $zip
    Write-Host "묶음: $zip"
}

switch ($Command) {
    'env' {
        $cc = if (Test-Path (Join-Path $UcrtBin 'gcc.exe')) { Join-Path $UcrtBin 'gcc.exe' } else { '없음' }
        Write-Host "환경: windows (PowerShell $($PSVersionTable.PSVersion)), MSYS2: $Msys, gcc: $cc"
    }
    'setup' { Invoke-Setup }
    'build' { Invoke-Build $Preset }
    'test' { Invoke-Test $Preset $(if ($Rest) { $Rest } else { @() }) }
    'golden' {
        Invoke-Build $Preset
        Push-Location $Root
        try { cmake --build --preset $Preset --target update-golden; if ($LASTEXITCODE -ne 0) { exit 1 } } finally { Pop-Location }
        Write-Host "갱신 완료. 'git diff tests/'로 바뀐 내용을 확인한 뒤 커밋하세요."
    }
    'install' { Invoke-Install $InstallDir }
    'uninstall' { Invoke-Uninstall $InstallDir }
    'package' { Invoke-Package }
    'clean' { Remove-Item -Recurse -Force (Join-Path $Root 'build') -ErrorAction SilentlyContinue; Write-Host 'build/ 삭제' }
    'help' { Get-Content $PSCommandPath -Encoding UTF8 | Select-Object -Skip 1 -First 19 | ForEach-Object { $_ -replace '^# ?', '' } }
    default { Write-Host "알 수 없는 명령: $Command ('help' 참고)"; exit 2 }
}
exit 0
