@echo off
cd /d "%~dp0"

set CMAKE="C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
if not exist %CMAKE% (
    echo [ERROR] Visual Studio cmake not found. Install VS2022 with the C++ workload.
    pause
    exit /b 1
)

%CMAKE% -S . -B build -G "Visual Studio 17 2022" -A x64
if errorlevel 1 (
    echo [ERROR] configure failed
    pause
    exit /b 1
)

%CMAKE% --build build --config Release
if errorlevel 1 (
    echo [ERROR] build failed
    pause
    exit /b 1
)

echo.
echo Build OK: build\Release\backrooms.exe
echo Double-click run.bat to start
pause
