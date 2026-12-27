# Build the editor target and run every Pressure test. Exit code 0 means both passed.
# Usage (close the game and editor first):  powershell -File Pressure/Scripts/check.ps1
# Set UE_ROOT if Unreal is not in "%USERPROFILE%\Epic Games\UE_5.9".
$ErrorActionPreference = 'Stop'
$engine = if ($env:UE_ROOT) { $env:UE_ROOT } else { Join-Path $env:USERPROFILE 'Epic Games\UE_5.9' }
$root = Split-Path $PSScriptRoot -Parent
$project = Join-Path $root 'Pressure.uproject'
$log = Join-Path $root 'Saved\Logs\PressureCheck.log'

& (Join-Path $engine 'Engine\Build\BatchFiles\Build.bat') PressureEditor Win64 Development "-Project=$project" -WaitMutex
if ($LASTEXITCODE -ne 0) { Write-Host 'BUILD FAILED'; exit 1 }

Remove-Item $log -ErrorAction SilentlyContinue
& (Join-Path $engine 'Engine\Binaries\Win64\UnrealEditor-Cmd.exe') $project '-ExecCmds=Automation RunTests Pressure; Quit' -unattended -nosplash -nullrhi '-log=PressureCheck.log' | Out-Null
# The editor's exit code is not reliable, so count the results in the log.
if (-not (Test-Path $log)) { Write-Host "TESTS DID NOT RUN: no log at $log"; exit 1 }
$passed = @(Select-String -Path $log -SimpleMatch 'Result={Success}').Count
$failed = @(Select-String -Path $log -SimpleMatch 'Result={Fail')
$failed | ForEach-Object { Write-Host $_.Line }
Write-Host "Tests: $passed passed, $($failed.Count) failed"
if ($passed -eq 0 -or $failed.Count -gt 0) { exit 1 }
