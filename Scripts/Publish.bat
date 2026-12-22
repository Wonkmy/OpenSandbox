@echo off
setlocal EnableExtensions DisableDelayedExpansion
pushd "%~dp0.." || exit /b 1
chcp 65001 >nul
set "APP=%~1"
set "INTERACTIVE="
if not defined APP (
    set "INTERACTIVE=1"
    echo ===== OpenSandbox 独立发布 Windows x64 =====
    echo 可选项目: FluidTool  Sandbox
    for /d %%D in ("Sources\Applications\*") do if exist "%%D\CMakeLists.txt" echo           %%~nxD
    echo.
    set /p "APP=输入项目名，直接回车发布全部: "
)
if not defined APP set "APP=all"
powershell.exe -NoProfile -Command "if ($env:APP -cnotmatch '^[A-Za-z][A-Za-z0-9_]*$') {exit 1}"
if errorlevel 1 goto invalid

rem 使用工程已有的 CMake 和 VS 版本，在独立目录生成 Release 工程。
set "CMAKE_EXE=cmake.exe"
set "GEN="
if exist "build\CMakeCache.txt" (
    for /f "tokens=1,* delims==" %%A in ('findstr /b "CMAKE_COMMAND:INTERNAL=" build\CMakeCache.txt') do if exist "%%B" set "CMAKE_EXE=%%B"
    for /f "tokens=1,* delims==" %%A in ('findstr /b /c:"CMAKE_GENERATOR:INTERNAL=Visual Studio" build\CMakeCache.txt') do set "GEN=%%B"
)
set "OPTIONS=-A x64"
if defined GEN set "OPTIONS=-G "%GEN%" -A x64"
set "BUILD=build\portable-x64"
set "OUT=%CD%\out\Publish"
set "MATCH="
if /i "%APP%"=="all" set "MATCH=all"
for %%N in (FluidTool Sandbox) do if /i "%APP%"=="%%N" set "MATCH=%%N"
for /d %%D in ("Sources\Applications\*") do if exist "%%D\CMakeLists.txt" if /i "%APP%"=="%%~nxD" set "MATCH=%%~nxD"
if not defined MATCH goto invalid

"%CMAKE_EXE%" -S . -B "%BUILD%" %OPTIONS% -DOPENSANDBOX_PORTABLE=ON -DBUILD_SHARED_LIBS=OFF
if errorlevel 1 goto failed
if "%MATCH%"=="all" (
    call :publish FluidTool || goto failed
    call :publish Sandbox || goto failed
    for /d %%D in ("Sources\Applications\*") do if exist "%%D\CMakeLists.txt" (
        call :publish "%%~nxD" || goto failed
    )
) else (
    call :publish "%MATCH%" || goto failed
)
echo.
echo 发布成功，请发送对应的 ZIP 文件: "%OUT%"
popd
if defined INTERACTIVE pause
exit /b 0

:publish
set "NAME=%~1"
echo ===== 正在发布 %NAME% =====
"%CMAKE_EXE%" --build "%BUILD%" --config Release --target "%NAME%" --parallel || exit /b 1
rem 每次使用空目录，避免旧资源混入。打包成功后才替换同名 ZIP。
set "STAGE=%CD%\%BUILD%\package-%NAME%-%RANDOM%-%RANDOM%"
mkdir "%STAGE%" || exit /b 1
"%CMAKE_EXE%" --install "%BUILD%" --config Release --component "%NAME%" --prefix "%STAGE%\%NAME%" || exit /b 1
if not exist "%STAGE%\%NAME%\%NAME%.exe" exit /b 1
if not exist "%OUT%" mkdir "%OUT%"
pushd "%STAGE%" || exit /b 1
"%CMAKE_EXE%" -E tar cf "%NAME%.zip" --format=zip "%NAME%"
if errorlevel 1 (
    popd
    exit /b 1
)
popd
move /Y "%STAGE%\%NAME%.zip" "%OUT%\%NAME%-Win64.zip" >nul || exit /b 1
powershell.exe -NoProfile -Command "$p=[IO.Path]::GetFullPath($env:STAGE); $root=[IO.Path]::GetFullPath($env:BUILD); if ([IO.Path]::GetDirectoryName($p) -eq $root -and [IO.Path]::GetFileName($p) -match '^package-\w+-\d+-\d+$') {Remove-Item -LiteralPath $p -Recurse -Force}"
echo 已生成 %NAME%-Win64.zip
exit /b 0

:invalid
echo 项目名无效，请输入已存在的项目名。
:failed
echo 发布失败，请查看上方错误。
popd
if defined INTERACTIVE pause
exit /b 1
