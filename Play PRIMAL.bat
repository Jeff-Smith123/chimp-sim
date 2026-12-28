@echo off
setlocal
title PRIMAL
set "GAME=%~dp0unreal\Primal.uproject"
if not exist "%GAME%" (
    echo The game was not found here:
    echo   %GAME%
    echo Keep this file in the ClaudeForest folder, next to the unreal folder.
    pause
    exit /b 1
)

rem Look for the engine where unreal\Build.ps1 looks, and where this user registered it.
set "ENGINE=%UE59_ROOT%"
if not defined ENGINE for /f "usebackq delims=" %%E in (`powershell -NoProfile -ExecutionPolicy Bypass -Command "$m=Join-Path $env:ProgramData 'Epic\UnrealEngineLauncher\LauncherInstalled.dat'; $e=$null; if(Test-Path -LiteralPath $m){$e=((Get-Content -Raw -LiteralPath $m|ConvertFrom-Json).InstallationList|Where-Object AppName -eq 'UE_5.9'|Select-Object -First 1).InstallLocation}; if(-not $e){$r=(Get-ItemProperty -LiteralPath 'HKLM:\SOFTWARE\EpicGames\Unreal Engine\5.9' -ErrorAction SilentlyContinue).InstalledDirectory; $u=(Get-ItemProperty -LiteralPath 'HKCU:\Software\Epic Games\Unreal Engine\Builds' -ErrorAction SilentlyContinue).'5.9'; $e=@($u,$r,(Join-Path $env:ProgramFiles 'Epic Games\UE_5.9'))|Where-Object{$_ -and (Test-Path -LiteralPath (Join-Path $_ 'Engine\Build\Build.version'))}|Select-Object -First 1}; $e"`) do set "ENGINE=%%E"
if not exist "%ENGINE%\Engine\Binaries\Win64\UnrealEditor.exe" (
    echo Unreal Engine 5.9 was not found.
    echo Install it in the Epic Games Launcher, then double-click this file again.
    pause
    exit /b 1
)

set "PRIMAL_ENGINE=%ENGINE%\Engine\Binaries\Win64\UnrealEditor.exe"
set "PRIMAL_GAME=%GAME%"
set "PRIMAL_FILE=%~f0"
set PRIMAL_EXTRA=%*
rem The lines after the PowerShell mark at the end of this file start the game and wait for its window.
powershell -NoProfile -ExecutionPolicy Bypass -Command "Invoke-Expression ((Get-Content -Raw -LiteralPath $env:PRIMAL_FILE) -split '(?m)^rem ==== PowerShell ====\r?$')[1]"
if errorlevel 1 (
    echo.
    pause
)
exit /b

rem ==== PowerShell ====
$game = $env:PRIMAL_GAME
$running = @(Get-CimInstance Win32_Process -Filter "Name like 'UnrealEditor%'" |
    Where-Object { $_.CommandLine -and $_.CommandLine.Replace('/', '\').IndexOf($game, [StringComparison]::OrdinalIgnoreCase) -ge 0 -and $_.CommandLine -match '\s-game(\s|$)' })
if ($running) {
    Write-Host 'PRIMAL is already running or still loading, so it was not started again.'
    Write-Host 'Look for its window in the taskbar. If you just started it, give it a minute or two.'
    exit 1
}
Write-Host 'PRIMAL is loading, this can take a minute or two.'
Write-Host 'This window closes by itself when the game is there.'
Write-Host ''
Write-Host '  WASD move    Shift run    Space jump    Mouse look    Wheel zoom'
Write-Host '  Esc or P menu    F11 full screen'
Write-Host '  To quit: open the menu and hold Q'
Write-Host ''
$begin = Get-Date
$options = "`"$game`" -game -nosplash -HighForest -ResX=1920 -ResY=1080 -windowed -NoScreenMessages -NoLiveCoding $env:PRIMAL_EXTRA"
try { $play = Start-Process -FilePath $env:PRIMAL_ENGINE -ArgumentList $options.Trim() -PassThru -ErrorAction Stop }
catch { Write-Host "The game could not be started: $($_.Exception.Message)"; exit 1 }
$null = $play.Handle
$told = $false
while ($true) {
    Start-Sleep -Milliseconds 500
    $play.Refresh()
    if ($play.HasExited) { break }
    if ($play.MainWindowHandle -ne 0) {
        Write-Host 'The game window is open. It can stay black for a moment while the forest loads.'
        Start-Sleep 4
        exit 0
    }
    if (-not $told -and ((Get-Date) - $begin).TotalSeconds -gt 120) {
        Write-Host 'Still loading. It is slower when the PC is busy with something else.'
        $told = $true
    }
}
Write-Host "The game closed before its window opened (code $($play.ExitCode))."
$log = Join-Path (Split-Path $game) 'Saved\Logs\Primal.log'
if ((Test-Path -LiteralPath $log) -and (Get-Item -LiteralPath $log).LastWriteTime -ge $begin) {
    $why = @(Select-String -LiteralPath $log -Pattern 'Fatal error|Assertion failed|Critical error|Error:' | Select-Object -First 5)
    if ($why) { Write-Host 'The log says:'; foreach ($line in $why) { Write-Host "  $($line.Line)" } }
    Write-Host "Full log: $log"
}
else { Write-Host 'It did not write a log.' }
exit 1
