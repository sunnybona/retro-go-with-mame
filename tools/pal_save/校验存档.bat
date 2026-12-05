@echo off
chcp 936 >nul
setlocal
cd /d "%~dp0"

set "SRC=%~1"
if "%SRC%"=="" set /p SRC=输入要检查的 .rpg 路径:
if not exist "%SRC%" (
  echo 找不到文件：%SRC%
  pause
  exit /b 1
)

python "verify_save.py" "%SRC%"
echo.
pause
