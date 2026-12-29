@echo off
setlocal
cd /d "%~dp0"
rem Optional: build.cmd -Port COM6 also flashes the panel.
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "..\PicoDeck-ED-Display-CrowPanel\tools\build.ps1" -Project PicoDeck-ED-Info-CrowPanel %*
if errorlevel 1 (
    echo.
    echo BUILD FAILED
    pause
    exit /b 1
)
echo.
echo BUILD OK
echo Firmware: dist\PicoDeck-ED-Info-CrowPanel.bin
pause
