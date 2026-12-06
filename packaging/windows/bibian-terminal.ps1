# Start menu "bibian terminal": makes bbnc usable in this window and shows its status.
# Right after installing, the new user PATH may not reach this window yet, so put {app}\bin first.
# ASCII only: Windows PowerShell 5.1 misreads UTF-8 files without a BOM.
$bin = Join-Path $PSScriptRoot 'bin'
$env:Path = "$bin;$env:Path"
Write-Host "bibian terminal - type 'bbnc help' to see the commands."
Write-Host ''
& (Join-Path $bin 'bbnc.exe') doctor
