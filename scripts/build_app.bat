@echo off
rem ---------------------------------------------------------------------------
rem Build one app:   scripts\build_app.bat pal-go
rem                  scripts\build_app.bat mame-go
rem                  scripts\build_app.bat launcher
rem ---------------------------------------------------------------------------
setlocal
call "%~dp0env.bat" || exit /b 1
cd /d "%REPO_ROOT%"

set "APP=%~1"
if "%APP%"=="" (
    echo usage: build_app.bat ^<app^>
    echo   apps: launcher pal-go mame-go openlara duke3d-go
    exit /b 1
)

call "%IDF_EXPORT%" >nul 2>&1
python rg_tool.py build %APP% --target %TARGET%
exit /b %ERRORLEVEL%
