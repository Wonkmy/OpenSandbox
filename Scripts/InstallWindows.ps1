$ErrorActionPreference = 'Stop'
$source = Split-Path -Parent $PSScriptRoot
$target = $source

function Find-GamePython {
    $paths = @("$env:LOCALAPPDATA\Programs\Python\Python312\python.exe")
    $paths += @(Get-Command python.exe -All -ErrorAction SilentlyContinue | Select-Object -ExpandProperty Source)
    foreach ($path in $paths) {
        if ((Test-Path -LiteralPath $path) -and $path -notlike '*\WindowsApps\*') {
            & $path -I -c "import sys; sys.exit(sys.version_info < (3,10))"
            if ($LASTEXITCODE -eq 0) { return $path }
        }
    }
}

function Find-GameCompiler {
    $tool = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    if (Test-Path -LiteralPath $tool) {
        return (& $tool -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath)
    }
}

function Find-GameCMake {
    $tool = Get-Command cmake.exe -ErrorAction SilentlyContinue
    if ($tool -and $tool.Version -ge [version]'3.20') { return $tool.Source }
    $standard = Get-Command "$env:ProgramFiles\CMake\bin\cmake.exe" -ErrorAction SilentlyContinue
    if ($standard -and $standard.Version -ge [version]'3.20') {
        return $standard.Source
    }
}

function Install-GameComponent($package, $options) {
    Write-Host "正在准备 $package，请稍候..."
    $params = @('install','--id',$package,'--exact','--source','winget','--accept-source-agreements','--accept-package-agreements')
    if ($options) { $params += @('--override',$options) }
    & winget.exe @params
    if ($LASTEXITCODE -ne 0) { throw "$package 未安装完成。请根据上面的提示处理后重新双击安装。" }
    $env:Path = [Environment]::GetEnvironmentVariable('Path','Machine') + ';' + [Environment]::GetEnvironmentVariable('Path','User')
}

Write-Host "正在检查这台电脑需要哪些组件..."
$packages = @()
if (!(Find-GamePython)) { $packages += 'Python.Python.3.12' }
if (!(Find-GameCMake)) { $packages += 'Kitware.CMake' }
$kits = Get-ItemPropertyValue -LiteralPath 'HKLM:\SOFTWARE\Microsoft\Windows Kits\Installed Roots' -Name KitsRoot10 -ErrorAction SilentlyContinue
if (!(Find-GameCompiler) -or !$kits -or !(Test-Path "$kits\Lib\10.*\um\x64\kernel32.lib")) {
    $packages += 'Microsoft.VisualStudio.2022.BuildTools'
}
if ($packages.Count) {
    if (!(Get-Command winget.exe -ErrorAction SilentlyContinue)) {
        throw '请先从 Microsoft Store 安装或更新「应用安装程序」，再双击安装。'
    }
    Add-Type -AssemblyName System.Windows.Forms
    $message = "需要下载 $($packages -join '、')。首次安装可能需要数 GB 空间和管理员确认。是否同意这些软件的许可条款并继续？"
    if ([System.Windows.Forms.MessageBox]::Show($message, '安装 OpenSandbox', 'YesNo', 'Question') -ne 'Yes') {
        throw '已取消安装。'
    }
    foreach ($package in $packages) {
        if ($package -like '*BuildTools') {
            Install-GameComponent $package '--wait --passive --norestart --add Microsoft.VisualStudio.Workload.VCTools --includeRecommended'
        } else {
            Install-GameComponent $package
        }
    }
}
$python = Find-GamePython
if (!$python -or !(Find-GameCMake) -or !(Find-GameCompiler)) {
    throw '组件尚未就绪，请重启电脑后再双击安装。'
}
# 分发版复制到用户目录，开发仓库继续原地注册。重复安装保留已有自定义文件。
if (Test-Path -LiteralPath "$source\distribution.txt") {
    $target = Join-Path $env:LOCALAPPDATA 'OpenSandbox\0.3'
    if (Test-Path -LiteralPath $target) {
        if (!(Test-Path -LiteralPath "$target\distribution.txt")) { throw "安装目录已被占用：$target" }
    } else {
        New-Item -ItemType Directory -Path $target | Out-Null
        Get-ChildItem -LiteralPath $source -Force | Where-Object { $_.Name -ne 'distribution.txt' } | Copy-Item -Destination $target -Recurse
        Copy-Item -LiteralPath "$source\distribution.txt" -Destination $target
    }
}
$env:Path = (Split-Path -Parent (Find-GameCMake)) + ';' + $env:Path
& $python -B -X utf8 "$target\Scripts\Setup.py" install
if ($LASTEXITCODE -ne 0) { exit 1 }
Write-Host "安装完成。重新打开 Codex 或 Claude Code，在自己的工作区说：用 OpenSandbox 做一款海盗游戏。" -ForegroundColor Green
