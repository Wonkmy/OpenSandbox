@echo off
setlocal EnableExtensions DisableDelayedExpansion
pushd "%~dp0.." || exit /b 1
set "APP_NAME=%~1"
if not defined APP_NAME set /p "APP_NAME=Project name (example: CubeDemo): "
if not defined APP_NAME goto failed

rem Validate before expanding interactive input in any command or path.
powershell.exe -NoProfile -Command "if ($env:APP_NAME -cnotmatch '^[A-Za-z][A-Za-z0-9_]*$' -or $env:APP_NAME -match '^(CON|PRN|AUX|NUL|COM[0-9]|LPT[0-9]|ALL_BUILD|ZERO_CHECK|INSTALL|PACKAGE|RUN_TESTS|all|clean|help|test|edit_cache|rebuild_cache|glad|glfw|glm|imgui|FluidToolOnly|OpenSandbox)$') { exit 1 }"
if errorlevel 1 (
    echo Invalid or reserved name. Start with a letter and use letters, digits or underscores.
    goto failed
)
set "DEST=Sources\Applications\%APP_NAME%"
if exist "Sources\%APP_NAME%" goto duplicate
if exist "%DEST%" goto duplicate

rem Prefer the CMake executable and generator already used by this solution.
set "CMAKE_EXE=cmake.exe"
set "OPTIONS=-G "Visual Studio 17 2022" -A x64"
if exist "build\CMakeCache.txt" (
    set "OPTIONS="
    for /f "tokens=1,* delims==" %%A in ('findstr /b "CMAKE_COMMAND:INTERNAL=" build\CMakeCache.txt') do if exist "%%B" set "CMAKE_EXE=%%B"
)
"%CMAKE_EXE%" --version >nul || goto failed
mkdir "%DEST%" || goto failed
xcopy "Scripts\ApplicationTemplate\*" "%DEST%" /E /I /Q /Y >nul || goto failed
"%CMAKE_EXE%" -S . -B build %OPTIONS%
if errorlevel 1 (
    echo Sources kept in %DEST%. After fixing the error, run cmake -S . -B build
    goto failed
)
echo Created %APP_NAME% in %DEST%. Reload OpenSandbox.sln and set it as startup project.
popd
if "%~1"=="" pause
exit /b 0

:duplicate
echo Project already exists. No files were changed.
:failed
popd
if "%~1"=="" pause
exit /b 1
