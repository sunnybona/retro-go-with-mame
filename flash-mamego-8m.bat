@echo off
setlocal

rem Retro-Go Pro: whole-image build + flash (8 MB mamerom partition)
rem Run this INSIDE the "ESP-IDF 5.3 CMD" window (IDF_PATH must be set).
rem Optional first argument overrides the serial port (default COM22).

if "%~1"=="" (set "PORT=COM22") else (set "PORT=%~1")

set "MAMEROM=0x800000"
set "PROJECT=E:\MyPlayground\retro-go-pro"

if "%IDF_PATH%"=="" (
    echo [ERROR] IDF_PATH is not set.
    echo         Open the "ESP-IDF 5.3 CMD" window first, then run this script.
    pause
    exit /b 1
)

cd /d "%PROJECT%" || (echo [ERROR] project folder not found: %PROJECT% & pause & exit /b 1)

echo === rg_tool.py install launcher mame-go  (mamerom=%MAMEROM%, port=%PORT%) ===
python rg_tool.py install launcher mame-go --target my-handheld --mamerom %MAMEROM% --port %PORT%
set "RC=%ERRORLEVEL%"

echo.
if "%RC%"=="0" (echo Done.) else (echo Failed, exit code %RC%.)
pause
exit /b %RC%
