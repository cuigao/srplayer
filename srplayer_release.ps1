# srplayer_release.ps1 - build and package a flat release directory.
# Reads build/exe/release settings from srplayer.env / srplayer.env.example.
# Compatible with Windows PowerShell 5.1 and PowerShell 7.

$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $false
$root = $PSScriptRoot
. (Join-Path $root 'srplayer_common.ps1')

function Show-ReleaseUsage {
    Write-Host @'
srplayer_release - 构建并打包 srplayer 发布目录（仅开发目录执行）

用法：
  .\srplayer_release.bat [options]

选项：
  --no-build     跳过构建，直接用现有构建产物重新打包
  --help, -h     显示本帮助

从 srplayer.env / srplayer.env.example 读取：
  RELEASE_DIR（默认 release\mainline）、BUILD_DIR、BUILD_CONFIG、DEPS_DIR、CMAKE_EXE 等。
  每次发布都会先清空 RELEASE_DIR 再复制（拒绝清空仓库根/盘符根/包含工程文件的目录）。

发布内容（平坦放在发布根）：
  7 个正式工具 exe + SDL2.dll / SDL2_image.dll + assets/ui/default/
  + data/songs/demo/ + srplayer_start/config/import_songs/common 脚本
  + srplayer.env.example。
  不复制本地 srplayer.env、assets/ui/original、其他本地歌曲、测试 exe、.lib/.pdb。
'@
}

$noBuild = $false
$showHelp = $false
foreach ($a in $args) {
    $low = ([string]$a).ToLowerInvariant()
    if ($low -eq '--no-build' -or $low -eq '--skip-build' -or $low -eq '-nobuild') {
        $noBuild = $true
        continue
    }
    if ($low -eq '--help' -or $low -eq '-h' -or $low -eq '/?') {
        $showHelp = $true
        continue
    }
    Write-Host "未知选项: $a" -ForegroundColor Red
    Write-Host ''
    Show-ReleaseUsage
    exit 1
}
if ($showHelp) {
    Show-ReleaseUsage
    exit 0
}

$exitCode = 1
$rootFull = [System.IO.Path]::GetFullPath($root)
Push-Location -LiteralPath $rootFull
try {
    $envPath = Get-SrplayerEnvPath -Root $rootFull
    $config = Get-SrplayerConfig -Root $rootFull -EnvPath $envPath

    if (-not (Test-Path -LiteralPath (Join-Path $rootFull 'CMakeLists.txt') -PathType Leaf) -or
        -not (Test-Path -LiteralPath (Join-Path $rootFull 'src') -PathType Container)) {
        throw ("未找到 CMake 工程（CMakeLists.txt / src）：当前目录看起来是发布布局。`r`n" +
               "发布脚本仅用于源码开发目录。")
    }

    if ($noBuild) {
        Write-Host '[1/5] 跳过构建（--no-build）'
    } else {
        Write-Host '[1/5] 构建 srplayer 工具链...'
        $buildScript = Join-Path $rootFull 'srplayer_build.ps1'
        if (-not (Test-Path -LiteralPath $buildScript -PathType Leaf)) {
            throw "找不到构建脚本: $buildScript"
        }
        $psExe = Join-Path $env:SystemRoot 'System32\WindowsPowerShell\v1.0\powershell.exe'
        if (-not (Test-Path -LiteralPath $psExe -PathType Leaf)) { $psExe = 'powershell.exe' }
        & $psExe -NoProfile -ExecutionPolicy Bypass -File $buildScript
        $buildRc = $LASTEXITCODE
        if ($null -eq $buildRc) { $buildRc = 0 }
        if ($buildRc -ne 0) {
            throw "构建失败 (exit $buildRc)，保留现有发布目录不变。"
        }
    }

    $buildDirValue = ([string]$config['BUILD_DIR']).Trim()
    if ($buildDirValue -eq '') { $buildDirValue = 'build-cmake' }
    $buildDirPath = Resolve-SrplayerPath -Root $rootFull -Value $buildDirValue
    $buildConfigName = ([string]$config['BUILD_CONFIG']).Trim()
    if ($buildConfigName -eq '') { $buildConfigName = 'Release' }
    $buildOut = Join-Path $buildDirPath $buildConfigName

    $releaseValue = ([string]$config['RELEASE_DIR']).Trim()
    if ($releaseValue -eq '') { $releaseValue = 'release\mainline' }
    $releaseFull = Resolve-SrplayerPath -Root $rootFull -Value $releaseValue

    $releaseClean = $releaseFull.TrimEnd('\', '/')
    $rootClean = $rootFull.TrimEnd('\', '/')
    $pathRoot = [System.IO.Path]::GetPathRoot($releaseFull).TrimEnd('\', '/')
    if ($releaseClean -ieq $rootClean) {
        throw "拒绝清空仓库根目录作为发布目录: $releaseFull"
    }
    if ($releaseClean -ieq $pathRoot) {
        throw "拒绝清空盘符根目录作为发布目录: $releaseFull"
    }
    if ($rootClean.StartsWith($releaseClean + '\', [System.StringComparison]::OrdinalIgnoreCase)) {
        throw "拒绝清空包含仓库的目录作为发布目录: $releaseFull"
    }

    $releaseExes = @('srplayer.exe', 'srimport.exe', 'srvalidate.exe', 'srreplay.exe', 'srchart.exe', 'srdfm.exe', 'srkgo.exe')
    $runtimeDlls = @('SDL2.dll', 'SDL2_image.dll')
    $scriptFiles = @('srplayer.env.example', 'srplayer_common.ps1',
                     'srplayer_start.ps1', 'srplayer_start.bat',
                     'srplayer_config.ps1', 'srplayer_config.bat',
                     'srplayer_import_songs.ps1', 'srplayer_import_songs.bat')
    $uiSource = Join-Path $rootFull 'assets\ui\default'
    $demoSource = Join-Path $rootFull 'data\songs\demo'

    $missing = @()
    foreach ($name in ($releaseExes + $runtimeDlls)) {
        $p = Join-Path $buildOut $name
        if (-not (Test-Path -LiteralPath $p -PathType Leaf)) { $missing += $p }
    }
    if (-not (Test-Path -LiteralPath (Join-Path $uiSource 'ui.json') -PathType Leaf)) {
        $missing += (Join-Path $uiSource 'ui.json')
    }
    if (-not (Test-Path -LiteralPath (Join-Path $uiSource 'textures') -PathType Container)) {
        $missing += (Join-Path $uiSource 'textures')
    }
    if (-not (Test-Path -LiteralPath (Join-Path $demoSource 'song.json') -PathType Leaf)) {
        $missing += (Join-Path $demoSource 'song.json')
    }
    foreach ($name in $scriptFiles) {
        $p = Join-Path $rootFull $name
        if (-not (Test-Path -LiteralPath $p -PathType Leaf)) { $missing += $p }
    }
    if ($missing.Count -gt 0) {
        $msg = "缺少发布源文件：`r`n"
        foreach ($m in $missing) { $msg += "  $m`r`n" }
        throw $msg.TrimEnd()
    }

    if (Test-Path -LiteralPath $releaseFull) {
        foreach ($marker in @('.git', 'CMakeLists.txt', 'CMakeCache.txt', 'src\reader\main.cpp')) {
            if (Test-Path -LiteralPath (Join-Path $releaseFull $marker)) {
                throw "拒绝清空目录（包含工程/构建文件 $marker）: $releaseFull"
            }
        }
    }

    Write-Host ("[2/5] 清空发布目录: {0}" -f $releaseFull)
    if (Test-Path -LiteralPath $releaseFull) {
        Remove-Item -LiteralPath $releaseFull -Recurse -Force
    }
    [void](New-Item -ItemType Directory -Path $releaseFull -Force)

    Write-Host '[3/5] 复制可执行文件与运行时 DLL...'
    foreach ($name in ($releaseExes + $runtimeDlls)) {
        Copy-Item -LiteralPath (Join-Path $buildOut $name) -Destination $releaseFull -Force
    }

    Write-Host '[4/5] 复制 default 主题、demo 曲目与启动/配置/导入脚本...'
    $releaseUiRoot = Join-Path $releaseFull 'assets\ui'
    [void](New-Item -ItemType Directory -Path $releaseUiRoot -Force)
    Copy-Item -LiteralPath $uiSource -Destination $releaseUiRoot -Recurse -Force
    $releaseSongsRoot = Join-Path $releaseFull 'data\songs'
    [void](New-Item -ItemType Directory -Path $releaseSongsRoot -Force)
    Copy-Item -LiteralPath $demoSource -Destination $releaseSongsRoot -Recurse -Force
    foreach ($name in $scriptFiles) {
        Copy-Item -LiteralPath (Join-Path $rootFull $name) -Destination $releaseFull -Force
    }

    Write-Host '[5/5] 校验发布内容...'
    $expected = @()
    $expected += $releaseExes
    $expected += $runtimeDlls
    $expected += 'assets\ui\default\ui.json'
    $expected += 'assets\ui\default\textures'
    $expected += 'data\songs\demo\song.json'
    $expected += $scriptFiles
    $missingAfter = @()
    foreach ($rel in $expected) {
        if (-not (Test-Path -LiteralPath (Join-Path $releaseFull $rel))) { $missingAfter += $rel }
    }
    if ($missingAfter.Count -gt 0) {
        throw ("发布校验失败，缺少: " + ($missingAfter -join ', '))
    }

    $bad = @()
    $allFiles = @(Get-ChildItem -LiteralPath $releaseFull -Recurse -File)
    foreach ($f in $allFiles) {
        if ($f.Name -like '*_test.exe') { $bad += $f.FullName }
        if ($f.Extension -ieq '.lib' -or $f.Extension -ieq '.pdb') { $bad += $f.FullName }
    }
    if (Test-Path -LiteralPath (Join-Path $releaseFull 'srplayer.env')) {
        $bad += (Join-Path $releaseFull 'srplayer.env')
    }
    if (Test-Path -LiteralPath (Join-Path $releaseFull 'assets\ui\original')) {
        $bad += (Join-Path $releaseFull 'assets\ui\original')
    }
    if ($bad.Count -gt 0) {
        $msg = "发布内容包含不应发布的文件：`r`n"
        foreach ($b in $bad) { $msg += "  $b`r`n" }
        throw $msg.TrimEnd()
    }

    $totalBytes = ($allFiles | Measure-Object -Property Length -Sum).Sum
    if ($null -eq $totalBytes) { $totalBytes = 0 }
    Write-Host ''
    Write-Host ("发布完成: {0}" -f $releaseFull)
    Write-Host ("文件数: {0}，总大小: {1:N2} MB" -f $allFiles.Count, ($totalBytes / 1MB))
    Write-Host '顶层内容:'
    foreach ($item in (Get-ChildItem -LiteralPath $releaseFull | Sort-Object Name)) {
        if ($item.PSIsContainer) {
            Write-Host ("  [dir]  " + $item.Name)
        } else {
            Write-Host ("  [file] " + $item.Name)
        }
    }
    Write-Host ''
    Write-Host '提示: 发布目录包含 assets/ui/default、data/songs/demo 与 srplayer.env.example；默认 UI_PACK=original，首次启动缺少 original 时会提示 GAME_DIR 并自动导入；想直接使用自带 default 主题可在 srplayer_config.bat 中选择 default；导入其他原版曲目可用 srplayer_import_songs.bat --all。'
    $exitCode = 0
} catch {
    Write-Host ("错误: " + $_.Exception.Message) -ForegroundColor Red
    $exitCode = 1
} finally {
    Pop-Location
}
exit $exitCode
