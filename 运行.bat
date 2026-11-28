@echo off
cd /d "%~dp0build\Release"
if not exist backrooms.exe (
    echo [ERROR] not built yet, please run build.bat first
    pause
    exit /b 1
)
start "" backrooms.exe
