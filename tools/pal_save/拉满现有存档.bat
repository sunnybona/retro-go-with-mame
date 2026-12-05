@echo off
chcp 936 >nul
setlocal enabledelayedexpansion
cd /d "%~dp0"

rem ===== 改成你的仙剑98安装目录 =====
set "GAME=H:\迅雷下载\ALI213.Pal98.Green\Pal98"

rem 用法1：把 .rpg 文件直接拖到本 bat 上
rem 用法2：双击后手动输入存档路径
set "SRC=%~1"
if "%SRC%"=="" set /p SRC=把要拉满的 .rpg 存档路径粘进来（可直接拖文件到本窗口）:

if not exist "%SRC%" (
  echo 找不到文件：%SRC%
  pause
  exit /b 1
)

for %%F in ("%SRC%") do (
  set "DIR=%%~dpF"
  set "NAME=%%~nF"
)

set "OUT=%DIR%%NAME%_max.rpg"

echo.
echo 输入：%SRC%
echo 输出：%OUT%
echo.
echo [1/2] 拉满角色（场景、剧情、物品、金钱全部保持原样）...
python "pal_make_max_save.py" patch "%SRC%" --game "%GAME%" --out "%OUT%"
if errorlevel 1 goto fail

echo.
echo [2/2] 回读校验...
python "verify_save.py" "%OUT%"

echo.
echo 完成。把这个 _max.rpg 改回原来的槽位名（1.rpg ~ 5.rpg）
echo 覆盖进 SD 卡 roms\sdlpal\ 即可。
pause
exit /b 0

:fail
echo.
echo !!! 失败，把报错发我 !!!
pause
exit /b 1
