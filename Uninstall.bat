@echo off
setlocal
chcp 65001 >nul
pushd "%~dp0" || (pause & exit /b 1)
python -V >nul 2>&1
if errorlevel 1 (
    echo 请安装 Python 3.10 或更高版本，并将 python 加入 PATH。
    popd
    pause
    exit /b 1
)
python -B -X utf8 Scripts\Setup.py uninstall
set "result=%errorlevel%"
popd
pause
exit /b %result%
