@echo off
rem ---------------------------------------------------------------------------
rem Dump the serial console to serial.log until Ctrl+C.
rem Handy for catches: a crash leaves its panic line and backtrace in the log.
rem   scripts\watch_serial.bat COM3
rem ---------------------------------------------------------------------------
setlocal
call "%~dp0env.bat" || exit /b 1
cd /d "%REPO_ROOT%"

set "PORT=%~1"
if "%PORT%"=="" set "PORT=COM3"

python "scripts\serial_log.py" %PORT% 115200
