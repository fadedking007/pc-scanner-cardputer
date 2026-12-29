@echo off
title Remove PC Scanner
if not exist "%~dp0Files\Installer.ps1" (
    echo.
    echo   Please unzip first: right-click the zip, choose "Extract All",
    echo   then open the new folder and run this again.
    echo.
    pause
    exit /b
)
rem "Bypass" applies to this one run only. It changes no settings.
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0Files\Installer.ps1" -Remove -Pc -BeamNG
pause
