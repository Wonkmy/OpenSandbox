# 发布目录只放成品和压缩包，编译中间文件、烘焙工具和临时文件另存。
$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
# 旧版把工具和分发文件混放在 out\SnowDemo 下。
# $work=Join-Path $root ('out\SnowDemo\'+(Get-Date -Format 'yyyyMMdd-HHmmss-fff'))
# $bin=Join-Path $work 'SnowMountain'
$stamp=Get-Date -Format 'yyyyMMdd-HHmmss-fff'
$work=Join-Path $root "build\raylib-dev\Package\$stamp"
$release=Join-Path $root "out\SnowRelease\$stamp"
$bin=Join-Path $release 'SnowMountain'
New-Item -ItemType Directory -Path $work -Force | Out-Null
$lib=Join-Path $root 'vendor\raylib\src'
New-Item -ItemType Directory -Path $bin -Force | Out-Null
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
    $pak=Join-Path $bin 'SnowMountain.pak'
    $keyFile=Join-Path $work 'SnowPackKey.inc'
    & cl.exe @flags /MP4 /DSNOW_TERRAIN_BAKER /std:c++20 /EHsc "/I$root" "/I$PSScriptRoot\include" @gameSources @objects "/Fe:$baker" /link /SUBSYSTEM:CONSOLE /OPT:REF /OPT:ICF opengl32.lib winmm.lib gdi32.lib user32.lib shell32.lib
    if ($LASTEXITCODE) { throw '场景预计算工具编译失败' }
    Push-Location -LiteralPath "$PSScriptRoot\Data"
    try {
        & $baker $pak $keyFile
        if ($LASTEXITCODE) { throw '场景预计算失败，已停止打包' }
    } finally { Pop-Location }
    <# 旧版逐一检查散装场景，正式版改由烘焙器验证八个场景均已写入后再完成封包。
    foreach ($id in 1..5) {
        $names=@("mountain_0$id.smt")
        if ($id -ge 3) { $names+="mountain_0$id.trial.smt" }
        foreach ($name in $names) {
            $asset=Get-Item -LiteralPath (Join-Path $terrain $name) -ErrorAction Stop
            if (!$asset.Length) { throw "预计算场景为空 $name" }
        }
    }
    #>
    if (!(Get-Item -LiteralPath $pak).Length -or !(Get-Item -LiteralPath $keyFile).Length) { throw '资源包或构建密钥缺失' }
    & cl.exe @flags /MP4 /DSNOW_PACKED_TERRAIN Summit.res /std:c++20 /EHsc "/I$work" "/I$root" "/I$PSScriptRoot\include" @gameSources @objects "/Fe:$bin\SnowMountain.exe" /link /SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup /OPT:REF /OPT:ICF opengl32.lib winmm.lib gdi32.lib user32.lib shell32.lib
    if ($LASTEXITCODE) { throw 'SnowMountain 编译失败' }
    <# 旧版复制散装贴图和着色器。现已统一加密，禁止再复制到发布目录。
    Get-ChildItem -LiteralPath "$PSScriptRoot\Data" | Where-Object {
        $_.Name -notin @('Mountains','Terrain','TerrainCache') -and $_.Extension -ne '.obj'
    } | ForEach-Object {
        Copy-Item -LiteralPath $_.FullName -Destination "$bin\SnowMountain\Data" -Recurse
    }
    #>
    Copy-Item -LiteralPath "$PSScriptRoot\Data\OFL.txt" -Destination $bin
    # 正式包沿用操作说明，去掉旧试玩版标题。
    $guide=Get-Content -LiteralPath "$PSScriptRoot\试玩说明.txt" -Raw -Encoding UTF8
    $guide=$guide.Replace('请将 SnowMountain 文件夹和程序放在一起。','请将同一版本的 SnowMountain.pak 和 SnowMountain.exe 放在一起。')
    $guide -replace '^[^\r\n]+','雪境之巅    /    单机版' | Set-Content -LiteralPath "$bin\游戏说明.txt" -Encoding UTF8 -NoNewline
    Copy-Item -LiteralPath "$PSScriptRoot\CREDITS.md" -Destination $bin
    Copy-Item -LiteralPath "$lib\..\LICENSE" -Destination "$bin\raylib-LICENSE.txt"
    # 旧版固定文件名会覆盖上一次分发包。新包保留独立目录，并支持大体积 ZIP。
    # $archive=Join-Path $root 'out\雪境之巅_单机试玩版_地标更新_Win64.zip'
    # Compress-Archive -LiteralPath $bin -DestinationPath $archive -Force
    $archive=Join-Path $release '雪境之巅_Win64.zip'
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    # 资源已在加密前压缩，再压缩密文无法减小安装体积。
    [IO.Compression.ZipFile]::CreateFromDirectory($bin,$archive,[IO.Compression.CompressionLevel]::NoCompression,$true)
    Get-Item $archive | Select-Object FullName,Length
} finally { Pop-Location }

