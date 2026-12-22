@echo off
setlocal EnableExtensions DisableDelayedExpansion
chcp 65001 >nul
pushd "%~dp0" || (pause & exit /b 1)

:menu
echo.
echo ===== OpenSandbox 手动测试 =====
echo 1. 列出项目、技能和插件
echo 2. 编译并运行海盗游戏
echo 3. 预览海盗游戏并打开截图
echo 4. 模拟点击出航和按住 W，打开第 120 帧截图
echo 5. 打包海盗游戏并打开发布目录
echo 6. 创建并运行 MyGame（已存在时直接运行，不覆盖）
echo 7. Openverse 搜索海浪音效（联网）
echo 8. Poly Haven 搜索木材（联网）
echo 9. GitHub 搜索船只物理项目（联网）
echo B. Blender 转换本地 Hero_01.fbx（需安装 Blender 并加入 PATH）
echo W. 在用户目录 OpenSandboxDemo 中创建并运行新游戏
echo 0. 退出
choice /c 123456789BW0 /n /m "请选择 [1-9/B/W/0] "
set "selected=%errorlevel%"
if %selected% geq 12 goto end
if %selected% equ 0 goto end
if "%selected%"=="1" python CLI\osb.py list
if "%selected%"=="2" python CLI\osb.py run PirateBattle
if "%selected%"=="3" goto preview
if "%selected%"=="4" goto input
if "%selected%"=="5" goto publish
if "%selected%"=="6" goto create
if "%selected%"=="7" python CLI\osb.py plugin openverse audio "ocean waves"
if "%selected%"=="8" python CLI\osb.py plugin polyhaven search wood
if "%selected%"=="9" python CLI\osb.py plugin github "ship physics language:C++ license:mit"
if "%selected%"=="10" python CLI\osb.py plugin blender Res\Hero_01.fbx
if "%selected%"=="11" goto workspace
goto result

:workspace
if not exist "%USERPROFILE%\OpenSandboxDemo\" mkdir "%USERPROFILE%\OpenSandboxDemo"
pushd "%USERPROFILE%\OpenSandboxDemo" || goto result
if not exist Harbor\ python "%~dp0CLI\osb.py" create Harbor
python "%~dp0CLI\osb.py" run Harbor
set "code=%errorlevel%"
popd
if not "%code%"=="0" echo 请查看上面的错误信息。
pause
goto menu

:preview
set "extra="
goto capture

:input
rem 点击坐标按默认窗口布局设置，需目视确认是否进入游戏。
set "extra=--frames 120 --click 640 450 --key W"
:capture
powershell.exe -NoProfile -Command "$ErrorActionPreference='Stop'; $json = python CLI/osb.py preview PirateBattle %extra%; Write-Host $json; if ($LASTEXITCODE -ne 0) { exit 1 }; Invoke-Item -LiteralPath ($json | ConvertFrom-Json).image"
goto result

:publish
powershell.exe -NoProfile -Command "$ErrorActionPreference='Stop'; $json = python CLI/osb.py publish PirateBattle; Write-Host $json; if ($LASTEXITCODE -ne 0) { exit 1 }; Invoke-Item -LiteralPath (Split-Path -Parent ($json | ConvertFrom-Json).executable)"
goto result

:create
if exist "Sources\Applications\MyGame\" goto runGame
python CLI\osb.py create MyGame
if errorlevel 1 goto result
:runGame
python CLI\osb.py run MyGame

:result
if errorlevel 1 echo 执行失败，请查看上面的错误信息。
echo.
pause
goto menu

:end
popd
exit /b 0
