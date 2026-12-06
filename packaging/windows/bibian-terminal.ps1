# 시작 메뉴 "bibian terminal": 이 창에서 바로 bbnc를 쓸 수 있게 하고 상태를 보여 준다.
# 설치 직후라 새 PATH가 아직 이 창에 없을 수 있으므로 {app}\bin을 이 창의 PATH 앞에 붙인다.
$bin = Join-Path $PSScriptRoot 'bin'
$env:Path = "$bin;$env:Path"
Write-Host "bibian terminal - type 'bbnc help' to see the commands."
Write-Host ''
& (Join-Path $bin 'bbnc.exe') doctor
