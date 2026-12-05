@echo off
chcp 936 >nul
setlocal
cd /d "%~dp0"

rem ===== 改成你的仙剑98安装目录（只要有 Sss.mkf / Data.mkf 就能跑）=====
set "GAME=H:\迅雷下载\ALI213.Pal98.Green\Pal98"
set "OUT=1.rpg"

echo [1/2] 生成满级存档...
python "pal_make_max_save.py" gen --game "%GAME%" --out "%OUT%"
if errorlevel 1 goto fail

echo.
echo [2/2] 回读校验...
python "verify_save.py" "%OUT%"
if errorlevel 1 goto fail

echo.
echo 完成：%cd%\%OUT%
echo 拷到 SD 卡的 roms\sdlpal\ 目录（和 18 个 mkf 同级），
echo 开机进「仙剑」，读第 1 个存档即可。
pause
exit /b 0

:fail
echo.
echo !!! 上一步失败，请把上面的报错发我 !!!
pause
exit /b 1
