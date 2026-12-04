@echo off
rem ---------------------------------------------------------------------------
rem Build the whole firmware image: launcher + duke3d-go + openlara + pal-go
rem + mame-go, plus the 6 MB "mamerom" data partition used by mame-go.
rem Output: retro-go_s3-handheld.img
rem
rem Building the full image erases the NVS settings when flashed, so for a
rem routine update prefer: scripts\flash.bat COMx pal-go
rem ---------------------------------------------------------------------------
setlocal
call "%~dp0env.bat" || exit /b 1
cd /d "%REPO_ROOT%"

call "%IDF_EXPORT%" >nul 2>&1

for %%A in (launcher duke3d-go openlara pal-go mame-go) do (
    echo ==^> building %%A
    python rg_tool.py build %%A --target %TARGET% || goto :fail
)

echo ==^> packing image
python tools\mkfw.py ^
  --type esp32s3 --name Retro-Go --icon assets/icon.raw --version s3-handheld ^
  --target %TARGET% --bootloader launcher\build\bootloader\bootloader.bin ^
  retro-go_s3-handheld.img ^
  0 16 1572864 launcher   launcher\build\launcher.bin ^
  0 17 983040  duke3d-go  duke3d-go\build\duke3d-go.bin ^
  0 18 1179648 openlara   openlara\build\openlara.bin ^
  0 19 2621440 pal-go     pal-go\build\pal-go.bin ^
  0 20 2097152 mame-go    mame-go\build\mame-go.bin ^
  1 64 6291456 mamerom    none
if errorlevel 1 goto :fail

echo.
echo Done: retro-go_s3-handheld.img
exit /b 0

:fail
echo.
echo BUILD FAILED
exit /b 1
