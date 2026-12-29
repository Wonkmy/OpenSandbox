@echo off
setlocal
set "shell=powershell.exe"
where pwsh.exe >nul 2>&1
if not errorlevel 1 set "shell=pwsh.exe"

"%shell%" -NoProfile -ExecutionPolicy Bypass -File "%~dp0SnowMountain\Package.ps1"
set "result=%errorlevel%"
if not "%result%"=="0" echo SnowMountain publish failed. See the error above.
if "%result%"=="0" echo Published to "%~dp0Publish"
if /i not "%~1"=="--no-pause" pause
exit /b %result%
