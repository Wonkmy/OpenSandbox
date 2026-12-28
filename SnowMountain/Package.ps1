# 在独立目录构建静态链接的试玩版，不覆盖 VS 项目的输出和个人记录。
$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
$work=Join-Path $root ('out\SnowDemo\'+(Get-Date -Format 'yyyyMMdd-HHmmss-fff'))
$bin=Join-Path $work 'SnowMountain'
$lib=Join-Path $root 'vendor\raylib\src'
New-Item -ItemType Directory -Path "$bin\SnowMountain" -Force | Out-Null
$env:TEMP=$work
$env:TMP=$work
$env:VSCMD_SKIP_SENDTELEMETRY='1'
$vs=& "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
$vc=(Get-ChildItem "$vs\VC\Tools\MSVC" -Directory | Sort-Object Name -Descending | Select-Object -First 1).FullName
$kits=(Get-ItemProperty 'HKLM:\SOFTWARE\Microsoft\Windows Kits\Installed Roots').KitsRoot10
$sdk=(Get-ChildItem "$kits\Include" -Directory | Sort-Object Name -Descending | Select-Object -First 1).Name
$env:INCLUDE="$vc\include;$kits\Include\$sdk\ucrt;$kits\Include\$sdk\um;$kits\Include\$sdk\shared"
$env:LIB="$vc\lib\x64;$kits\Lib\$sdk\ucrt\x64;$kits\Lib\$sdk\um\x64"
$env:PATH="$vc\bin\Hostx64\x64;$kits\bin\$sdk\x64;$env:PATH"
Push-Location $work
try {
    $flags=@('/nologo','/O2','/MT','/utf-8','/bigobj','/DNDEBUG','/D_CRT_SECURE_NO_WARNINGS',"/I$lib")
    $sources=@('rcore','rglfw','rshapes','rtextures','rtext','rmodels','raudio') | ForEach-Object { "$lib\$_.c" }
    & cl.exe @flags /c /MP4 /std:c11 /DPLATFORM_DESKTOP /DGRAPHICS_API_OPENGL_33 "/I$lib\external\glfw\include" @sources
    if ($LASTEXITCODE) { throw 'raylib 编译失败' }
    $objects=Get-ChildItem -Filter *.obj | Select-Object -ExpandProperty FullName
    & rc.exe /nologo "/I$PSScriptRoot" /fo Summit.res "$PSScriptRoot\Summit.rc"
    if ($LASTEXITCODE) { throw '图标编译失败' }
    # 原来仅编译 main.cpp。拆分后直接沿用 VS 工程的源文件清单，避免遗漏模块。
    # & cl.exe @flags Summit.res /std:c++20 /EHsc "/I$root" "$PSScriptRoot\main.cpp" @objects "/Fe:$bin\SnowMountain.exe" /link /SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup /OPT:REF /OPT:ICF opengl32.lib winmm.lib gdi32.lib user32.lib shell32.lib
    [xml]$project=Get-Content -LiteralPath "$root\SnowMountain.vcxproj" -Raw -Encoding UTF8
    $gameSources=$project.Project.ItemGroup.ClCompile | Where-Object { $_.Include } | ForEach-Object { Join-Path $root $_.Include }
    # 工具留在工作目录，不随包分发。始终从项目原始 OBJ 生成五座山与后三座的试玩版本。
    $baker=Join-Path $work 'SnowTerrainBaker.exe'
    $terrain=Join-Path $bin 'SnowMountain\Data\Terrain'
    & cl.exe @flags /DSNOW_TERRAIN_BAKER /std:c++20 /EHsc "/I$root" "/I$PSScriptRoot\include" @gameSources @objects "/Fe:$baker" /link /SUBSYSTEM:CONSOLE /OPT:REF /OPT:ICF opengl32.lib winmm.lib gdi32.lib user32.lib shell32.lib
    if ($LASTEXITCODE) { throw '场景预计算工具编译失败' }
    Push-Location -LiteralPath "$PSScriptRoot\Data"
    try {
        & $baker $terrain
        if ($LASTEXITCODE) { throw '场景预计算失败，已停止打包' }
    } finally { Pop-Location }
    foreach ($id in 1..5) {
        $names=@("mountain_0$id.smt")
        if ($id -ge 3) { $names+="mountain_0$id.trial.smt" }
        foreach ($name in $names) {
            $asset=Get-Item -LiteralPath (Join-Path $terrain $name) -ErrorAction Stop
            if (!$asset.Length) { throw "预计算场景为空 $name" }
        }
    }
    & cl.exe @flags /DSNOW_PACKED_TERRAIN Summit.res /std:c++20 /EHsc "/I$root" "/I$PSScriptRoot\include" @gameSources @objects "/Fe:$bin\SnowMountain.exe" /link /SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup /OPT:REF /OPT:ICF opengl32.lib winmm.lib gdi32.lib user32.lib shell32.lib
    if ($LASTEXITCODE) { throw 'SnowMountain 编译失败' }
    # 原 Copy-Item 复制整个 Data 会带上可编辑 OBJ。只复制其他运行时资源。
    Get-ChildItem -LiteralPath "$PSScriptRoot\Data" | Where-Object {
        $_.Name -notin @('Mountains','Terrain','TerrainCache') -and $_.Extension -ne '.obj'
    } | ForEach-Object {
        Copy-Item -LiteralPath $_.FullName -Destination "$bin\SnowMountain\Data" -Recurse
    }
    Copy-Item -LiteralPath "$PSScriptRoot\试玩说明.txt","$PSScriptRoot\CREDITS.md" -Destination $bin
    Copy-Item -LiteralPath "$lib\..\LICENSE" -Destination "$bin\raylib-LICENSE.txt"
    $archive=Join-Path $root 'out\雪境之巅_单机试玩版_地标更新_Win64.zip'
    Compress-Archive -LiteralPath $bin -DestinationPath $archive -Force
    Get-Item $archive | Select-Object FullName,Length
} finally { Pop-Location }

