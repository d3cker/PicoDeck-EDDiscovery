@echo off
setlocal
cd /d "%~dp0"
rem Optional: build.cmd -Port COM6 also flashes the panel.
powershell.exe -NoProfile -ExecutionPolicy Bypass -File ".\tools\build.ps1" %*
if errorlevel 1 (
    echo.
    echo BUILD FAILED
    pause
    exit /b 1
)
echo.
echo BUILD OK
echo Firmware: dist\PicoDeck-ED-Display-CrowPanel.bin
pause
