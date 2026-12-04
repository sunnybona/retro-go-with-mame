@echo off
rem ---------------------------------------------------------------------------
rem Flash helper.
rem
rem   scripts\flash.bat COM3                full image from 0x0 (ERASES NVS)
rem   scripts\flash.bat COM3 pal-go         only the app partition (keeps NVS)
rem   scripts\flash.bat COM3 mame-go
rem   scripts\flash.bat COM3 table          only the partition table (adds mamerom)
rem
rem The core board has no auto-reset circuit: hold BOOT, run the command,
rem release BOOT when "Connecting..." appears.
rem ---------------------------------------------------------------------------
setlocal
call "%~dp0env.bat" || exit /b 1
cd /d "%REPO_ROOT%"

set "PORT=%~1"
set "WHAT=%~2"
if "%PORT%"=="" (
    echo usage: flash.bat ^<COMx^> [app^|table]
    exit /b 1
)
if "%WHAT%"=="" set "WHAT=image"

call "%IDF_EXPORT%" >nul 2>&1

if /i "%WHAT%"=="image" (
    if not exist retro-go_s3-handheld.img (
        echo [ERROR] retro-go_s3-handheld.img not found, run build_image.bat first
        exit /b 1
    )
    python -m esptool --chip esp32s3 -p %PORT% -b 460800 --before default_reset --after hard_reset ^
        write_flash -z 0x0 retro-go_s3-handheld.img
    exit /b %ERRORLEVEL%
)

if /i "%WHAT%"=="table" (
    if not exist partition_table.bin (
        if exist pt_mamerom.bin (
            copy /y pt_mamerom.bin partition_table.bin >nul
        ) else (
            echo [ERROR] partition_table.bin / pt_mamerom.bin not found.
            echo         Take either file from the release assets.
            exit /b 1
        )
    )
    python -m esptool --chip esp32s3 -p %PORT% -b 460800 --before default_reset --after hard_reset ^
        write_flash 0x8000 partition_table.bin
    exit /b %ERRORLEVEL%
)

rem --- single app: offset taken from the partition table in rg_tool.py -------
for %%A in (launcher pal-go mame-go duke3d-go openlara) do (
    if /i "%WHAT%"=="%%A" (
        python rg_tool.py flash %%A --target %TARGET% --port %PORT%
        exit /b %ERRORLEVEL%
    )
)
echo unknown target: %WHAT%
exit /b 1
