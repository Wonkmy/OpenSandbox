# 发布目录只放成品和压缩包，编译中间文件、烘焙工具和临时文件另存。
param([switch]$ZipOnly)
$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
# 旧版把工具和分发文件混放在 out\SnowDemo 下。
# $work=Join-Path $root ('out\SnowDemo\'+(Get-Date -Format 'yyyyMMdd-HHmmss-fff'))
# $bin=Join-Path $work 'SnowMountain'
# 旧版按时间戳保留每次发布。现在只在中间文件目录准备成品，成功后整体替换 Publish。
# $stamp=Get-Date -Format 'yyyyMMdd-HHmmss-fff'
# $work=Join-Path $root "build\raylib-dev\Package\$stamp"
# $release=Join-Path $root "out\SnowRelease\$stamp"
$packageRoot=Join-Path $root 'build\raylib-dev\obj\Publish'
# 旧版 $latest=Join-Path $root 'out\SnowRelease\Latest'。现在 Publish 本身就是唯一的正式版。
$latest=Join-Path $root 'Publish'
$work=Join-Path $packageRoot ([guid]::NewGuid().ToString('N'))
$release=Join-Path $work 'Latest'
$previous=Join-Path $work 'Previous'
$bin=Join-Path $release 'SnowMountain'
$lib=Join-Path $root 'vendor\raylib\src'

# 发布清理仅限本项目创建的工作目录。禁止通过目录联接或符号链接越出项目。
function Assert-SnowPublishPath([string]$Path) {
    $full=[IO.Path]::GetFullPath($Path)
    if (!$full.StartsWith($root+'\',[StringComparison]::OrdinalIgnoreCase)) { throw "发布路径越界 $full" }
    while ($full -ne $root) {
        if ((Test-Path -LiteralPath $full) -and ((Get-Item -LiteralPath $full -Force).Attributes -band [IO.FileAttributes]::ReparsePoint)) {
            throw "发布目录不能使用链接 $full"
        }
        $full=Split-Path -LiteralPath $full
    }
}

Assert-SnowPublishPath $work
Assert-SnowPublishPath $latest
# 成品全部就绪才替换 Publish。此处只创建编译工作目录。
New-Item -ItemType Directory -Path $packageRoot -Force | Out-Null
$installed=$false
$oldTemp,$oldTmp,$oldPath,$oldInclude,$oldLib,$oldTelemetry=$env:TEMP,$env:TMP,$env:PATH,$env:INCLUDE,$env:LIB,$env:VSCMD_SKIP_SENDTELEMETRY
# 防止同时双击发布造成两套密钥或成品互相覆盖。
$lock=[IO.File]::Open((Join-Path $packageRoot 'publish.lock'),'OpenOrCreate','ReadWrite','None')
try {
    New-Item -ItemType Directory -Path $work | Out-Null
    New-Item -ItemType Directory -Path $bin -Force | Out-Null
    Write-Host '正在发布《雪境之巅》。本次会生成新密钥，EXE 和 PAK 必须配套分发。'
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
        # 独立发布脚本和 VS 共用网络源码，沿用发布版的 /MT，不混用调试库。
        $enet=Join-Path $root 'vendor\enet'
        $net=Join-Path $root 'SnowMountainNet'
        $enetSources=@('callbacks','compress','host','list','packet','peer','protocol','win32') | ForEach-Object { "$enet\$_.c" }
        & cl.exe @flags /c /MP4 /std:c11 "/I$enet\include" @enetSources
        if ($LASTEXITCODE) { throw 'ENet 编译失败' }
        $objects=Get-ChildItem -Filter *.obj | Select-Object -ExpandProperty FullName
        & rc.exe /nologo "/I$PSScriptRoot" /fo Summit.res "$PSScriptRoot\Summit.rc"
        if ($LASTEXITCODE) { throw '图标编译失败' }
        # 原来仅编译 main.cpp。拆分后直接沿用 VS 工程的源文件清单，避免遗漏模块。
        # & cl.exe @flags Summit.res /std:c++20 /EHsc "/I$root" "$PSScriptRoot\main.cpp" @objects "/Fe:$bin\SnowMountain.exe" /link /SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup /OPT:REF /OPT:ICF opengl32.lib winmm.lib gdi32.lib user32.lib shell32.lib
        # 工程从仓库根目录迁入 SnowMountain，源文件清单也相对该目录解析。
        [xml]$project=Get-Content -LiteralPath "$PSScriptRoot\SnowMountain.vcxproj" -Raw -Encoding UTF8
        $gameSources=$project.Project.ItemGroup.ClCompile | Where-Object { $_.Include } | ForEach-Object { Join-Path $PSScriptRoot $_.Include }
        $gameSources+=@("$net\src\Transport.cpp","$net\src\RoomProtocol.cpp","$net\src\RoomClient.cpp")
        $flags+="/I$net\include"
        # 烘焙器和客户端都会编译 Transport.cpp，同样需要 ENet 头文件。
        $flags+="/I$enet\include"
        $objects+='ws2_32.lib'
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
        # 旧说明只说同一版本，重发相同版本也会更换密钥。
        # $guide=$guide.Replace('请将 SnowMountain 文件夹和程序放在一起。','请将同一版本的 SnowMountain.pak 和 SnowMountain.exe 放在一起。')
        $guide=$guide.Replace('请将 SnowMountain 文件夹和程序放在一起。','请将同一次发布的 SnowMountain.pak 和 SnowMountain.exe 放在一起，更新时请同时替换这两个文件。')
        # 试玩说明仍描述开发版的目录，正式版按 Windows 当前用户分别保存。
        $guide=$guide.Replace('请先完整解压到可写文件夹，双击 SnowMountain.exe。','请先完整解压，双击 SnowMountain.exe。')
        $playerGuide=@(
            '显卡需支持 OpenGL 3.3。'
            '个人数据位于 Windows「文档」下的 SnowMountain 文件夹。Saves 保存探险进度、登顶时间和地图探索记录，Photos 保存照片，settings.ini 保存游戏设置。'
            '首次创建 Saves 时，会自动复制程序旁的旧存档、设置和 FieldJournal 照片。升级时请保留这些文件，不会覆盖文档中已有的设置和同名照片。'
        ) -join [Environment]::NewLine
        $guide=$guide.Replace('显卡需支持 OpenGL 3.3。',$playerGuide)
        $guide=$guide.Replace('程序旁的 exploration_01.bin','Saves 中的 exploration_01.bin')
        $guide=$guide.Replace('程序旁的 summits.txt','Saves 中的 summits.txt')
        $guide=$guide.Replace('程序旁的 settings.ini','文档\SnowMountain\settings.ini')
        $guide=$guide.Replace('程序旁的 FieldJournal 目录','文档\SnowMountain\Photos 目录')
        $guide -replace '^[^\r\n]+','雪境之巅' | Set-Content -LiteralPath "$bin\游戏说明.txt" -Encoding UTF8 -NoNewline
        Copy-Item -LiteralPath "$PSScriptRoot\CREDITS.md" -Destination $bin
        Copy-Item -LiteralPath "$lib\..\LICENSE" -Destination "$bin\raylib-LICENSE.txt"
        Copy-Item -LiteralPath "$enet\LICENSE" -Destination "$bin\enet-LICENSE.txt"
        # 在临时目录生成 ZIP，写完前不影响上一次分发包。
        # $archive=Join-Path $root 'out\雪境之巅_单机试玩版_地标更新_Win64.zip'
        # Compress-Archive -LiteralPath $bin -DestinationPath $archive -Force
        $archive=Join-Path $release '雪境之巅_Win64.zip'
        Add-Type -AssemblyName System.IO.Compression.FileSystem
        # 资源已在加密前压缩，再压缩密文无法减小安装体积。
        [IO.Compression.ZipFile]::CreateFromDirectory($bin,$archive,[IO.Compression.CompressionLevel]::NoCompression,$true)
    } finally { Pop-Location }

    $exe=Join-Path $bin 'SnowMountain.exe'
    $notice='每次发布都会生成新密钥，EXE 和 PAK 必须配套分发。请直接分发本次完整 ZIP。'
    @(
        '雪境之巅  /  Windows x64 分发清单'
        $notice
        ''
        'SHA-256'
        foreach ($file in $archive,$exe,$pak) {
            $item=Get-Item -LiteralPath $file
            if (!$item.Length) { throw "发布文件为空 $file" }
            '{0}  {1}' -f (Get-FileHash -LiteralPath $file -Algorithm SHA256).Hash,$item.Name
        }
    ) | Set-Content -LiteralPath (Join-Path $release '分发文件清单.txt') -Encoding UTF8

    Assert-SnowPublishPath $release
    Assert-SnowPublishPath $previous
    Assert-SnowPublishPath $latest
    # 仅更新试玩 ZIP 时保留邀请资料。新包完成后同盘替换，不额外留一套解压文件。
    if ($ZipOnly) {
        New-Item -ItemType Directory -Path $latest -Force | Out-Null
        $targetZip=Join-Path $latest (Split-Path -Leaf $archive)
        Assert-SnowPublishPath $targetZip
        if (Test-Path -LiteralPath $targetZip -PathType Leaf) {
            [IO.File]::Replace($archive,$targetZip,[NullString]::Value)
        } else {
            [IO.File]::Move($archive,$targetZip)
        }
        $installed=$true
        Write-Host $notice
        Get-Item -LiteralPath $targetZip | Select-Object FullName,Length
        return
    }
    if (Test-Path -LiteralPath $latest) {
        # 本地旧版可能留下存档和照片，打完 ZIP 再保留供首次迁移，不带给玩家。
        if (!(Test-Path -LiteralPath $latest -PathType Container)) { throw 'Publish 路径被文件占用。' }
        if (Get-ChildItem -LiteralPath $latest -Recurse -Force -Attributes ReparsePoint) { throw 'Publish 中有链接，已停止替换。' }
        foreach ($dir in $latest,(Join-Path $latest 'SnowMountain')) {
            if (!(Test-Path -LiteralPath $dir -PathType Container)) { continue }
            $target=if ($dir -eq $latest) { $release } else { $bin }
            foreach ($file in Get-ChildItem -LiteralPath $dir -Force) {
                if (!(Test-Path -LiteralPath (Join-Path $target $file.Name))) {
                    Copy-Item -LiteralPath $file.FullName -Destination $target -Recurse -Force
                }
            }
        }
        [IO.Directory]::Move($latest,$previous)
    }
    try {
        [IO.Directory]::Move($release,$latest)
        $installed=$true
    } catch {
        if (Test-Path -LiteralPath $previous) { [IO.Directory]::Move($previous,$latest) }
        throw
    }
    Write-Host "发布完成  $latest"
    Write-Host $notice
    $archive=Join-Path $latest '雪境之巅_Win64.zip'
    Get-Item $archive | Select-Object FullName,Length
} finally {
    $lock.Dispose()
    $env:TEMP,$env:TMP,$env:PATH,$env:INCLUDE,$env:LIB,$env:VSCMD_SKIP_SENDTELEMETRY=$oldTemp,$oldTmp,$oldPath,$oldInclude,$oldLib,$oldTelemetry
    # 若回滚也被占用，保留上次成品以便找回。正常结束时移除临时密钥和构建产物。
    if (!$installed -and (Test-Path -LiteralPath $previous)) {
        Write-Warning "上次发布保留在 $previous"
    } elseif (Test-Path -LiteralPath $work) {
        Assert-SnowPublishPath $work
        Remove-Item -LiteralPath $work -Recurse -Force
    }
}
