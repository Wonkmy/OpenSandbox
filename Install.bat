@echo off
setlocal
chcp 65001 >nul
pushd "%~dp0" || (pause & exit /b 1)
rem 旧版直接调用 python -B -X utf8 Scripts\Setup.py install，缺少组件会中断。
rem 新版先检查依赖，经用户同意再安装，最后仍调用原注册逻辑。
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "Scripts\InstallWindows.ps1"
set "result=%errorlevel%"
popd
pause
exit /b %result%
