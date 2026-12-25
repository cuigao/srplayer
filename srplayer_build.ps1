# srplayer_build.ps1 - build srplayer toolchain (development layout only).
# Reads build settings from srplayer.env / srplayer.env.example.
# Compatible with Windows PowerShell 5.1 and PowerShell 7.

$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $false
$root = $PSScriptRoot
. (Join-Path $root 'srplayer_common.ps1')

function Show-BuildUsage {
    Write-Host @'
srplayer_build - 构建 srplayer 工具链（仅开发目录）

用法：
  .\srplayer_build.bat [options]

选项：
  --all          构建全部 CMake 默认目标（含测试）
  --tests        同时构建 16 个 C++ 测试程序
  --fetch-deps   local\deps 缺失时先运行 tools\fetch_deps.ps1
  --help, -h     显示本帮助

从 srplayer.env / srplayer.env.example 读取：
  BUILD_DIR（默认 build-cmake）、BUILD_CONFIG（默认 Release）、
  DEPS_DIR（默认 local\deps）、CMAKE_EXE（默认自动查找）、
  SRPLAYER_EXE、SRIMPORT_EXE（用于校验输出）。

默认构建目标：srplayer srimport srvalidate srreplay srchart srdfm srkgo
'@
}

$buildAll = $false
$buildTests = $false
$fetchDeps = $false
$showHelp = $false
foreach ($a in $args) {
    $low = ([string]$a).ToLowerInvariant()
    if ($low -eq '--all') { $buildAll = $true; continue }
    if ($low -eq '--tests') { $buildTests = $true; continue }
    if ($low -eq '--fetch-deps') { $fetchDeps = $true; continue }
    if ($low -eq '--help' -or $low -eq '-h' -or $low -eq '/?') { $showHelp = $true; continue }
    Write-Host "Unknown option: $a" -ForegroundColor Red
    Write-Host ''
    Show-BuildUsage
    exit 1
}
if ($showHelp) {
    Show-BuildUsage
    exit 0
}

function Test-SrplayerDeps {
    param([string]$DepsDir, [string]$RootDir)
    $required = @(
        'SDL2\include\SDL.h',
        'SDL2\lib\x64\SDL2.lib',
        'SDL2_image\include\SDL_image.h',
        'SDL2_image\lib\x64\SDL2_image.lib',
        'imgui\imgui.cpp',
        'miniaudio\miniaudio.h',
        'miniaudio\stb_vorbis.c'
    )
    foreach ($rel in $required) {
        if (-not (Test-Path -LiteralPath (Join-Path $DepsDir $rel) -PathType Leaf)) {
            return $false
        }
    }
    return $true
}

function Find-SrplayerCMake {
    param([string]$Configured, [string]$RootDir)
    if ($Configured -ne '' -and $Configured.ToLowerInvariant() -ne 'auto') {
        if ($Configured -match '[\\/]' -or [System.IO.Path]::IsPathRooted($Configured)) {
            $p = Resolve-SrplayerPath -Root $RootDir -Value $Configured
            if (Test-Path -LiteralPath $p -PathType Leaf) { return $p }
            throw "配置的 CMAKE_EXE 不存在: $p"
        }
        $cmd = Get-Command $Configured -ErrorAction SilentlyContinue
        if ($null -ne $cmd) { return $cmd.Path }
        $p = Resolve-SrplayerPath -Root $RootDir -Value $Configured
        if (Test-Path -LiteralPath $p -PathType Leaf) { return $p }
        throw "配置的 CMAKE_EXE 不存在: $p"
    }
    $cmd = Get-Command 'cmake' -ErrorAction SilentlyContinue
    if ($null -ne $cmd) { return $cmd.Path }
    foreach ($base in @($env:ProgramFiles, ${env:ProgramFiles(x86)})) {
        if ([string]::IsNullOrWhiteSpace($base)) { continue }
        $p = Join-Path $base 'CMake\bin\cmake.exe'
        if (Test-Path -LiteralPath $p -PathType Leaf) { return $p }
    }
    throw '[ERROR] CMake was not found in PATH or Program Files. Install CMake and add it to PATH, then run this script again.'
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
               "发布目录不需要构建，请直接运行 srplayer_start.bat。`r`n" +
               "构建脚本仅用于源码开发目录。")
    }

    $buildDirValue = ([string]$config['BUILD_DIR']).Trim()
    if ($buildDirValue -eq '') { $buildDirValue = 'build-cmake' }
    $buildDirPath = Resolve-SrplayerPath -Root $rootFull -Value $buildDirValue
    $buildConfigName = ([string]$config['BUILD_CONFIG']).Trim()
    if ($buildConfigName -eq '') { $buildConfigName = 'Release' }
    $depsValue = ([string]$config['DEPS_DIR']).Trim()
    if ($depsValue -eq '') { $depsValue = 'local\deps' }
    $depsPath = Resolve-SrplayerPath -Root $rootFull -Value $depsValue

    $cmake = Find-SrplayerCMake -Configured ([string]$config['CMAKE_EXE']).Trim() -RootDir $rootFull
    Write-Host "CMake: $cmake"

    if (-not (Test-SrplayerDeps -DepsDir $depsPath -RootDir $rootFull)) {
        if ($fetchDeps) {
            Write-Host 'local\deps is incomplete; fetching dependencies...'
            $fetchScript = Join-Path $rootFull 'tools\fetch_deps.ps1'
            if (-not (Test-Path -LiteralPath $fetchScript -PathType Leaf)) {
                throw "找不到依赖获取脚本: $fetchScript"
            }
            $psExe = Join-Path $env:SystemRoot 'System32\WindowsPowerShell\v1.0\powershell.exe'
            if (-not (Test-Path -LiteralPath $psExe -PathType Leaf)) { $psExe = 'powershell.exe' }
            & $psExe -NoProfile -ExecutionPolicy Bypass -File $fetchScript
            $fetchRc = $LASTEXITCODE
            if ($null -eq $fetchRc) { $fetchRc = 0 }
            if ($fetchRc -ne 0) { throw "fetch_deps.ps1 failed (exit $fetchRc)" }
        }
    }
    if (-not (Test-SrplayerDeps -DepsDir $depsPath -RootDir $rootFull)) {
        throw ("[ERROR] local\deps is missing required SDL2 / SDL2_image / ImGui / miniaudio files.`r`n" +
               "Run this first:`r`n  powershell -ExecutionPolicy Bypass -File tools\fetch_deps.ps1`r`n" +
               "Or run: srplayer_build.bat --fetch-deps")
    }

    Write-Host ''
    Write-Host ("[1/3] Configuring CMake in {0} ({1})..." -f $buildDirValue, $buildConfigName)
    $cachePath = Join-Path $buildDirPath 'CMakeCache.txt'
    $configureArgs = @('-S', $rootFull, '-B', $buildDirPath)
    if (-not (Test-Path -LiteralPath $cachePath -PathType Leaf)) {
        $configureArgs += ("-DCMAKE_BUILD_TYPE=" + $buildConfigName)
    }
    $configureArgs += ("-DSR_DEPS_DIR=" + $depsPath)
    & $cmake @configureArgs
    $rc = $LASTEXITCODE
    if ($null -eq $rc) { $rc = 0 }
    if ($rc -ne 0) { throw "CMake configure failed (exit $rc)" }

    $jobs = $env:NUMBER_OF_PROCESSORS
    if ([string]::IsNullOrWhiteSpace($jobs)) { $jobs = '4' }
    $targets = @('srplayer', 'srimport', 'srvalidate', 'srreplay', 'srchart', 'srdfm', 'srkgo')
    if ($buildTests) {
        $targets += @('sraudio_test', 'srchartparse_test', 'srconfig_test', 'srdfm_test',
                      'sreffect_test', 'srfreeplay_test', 'srhalo_test', 'srheadless_test',
                      'srheartbeat_test', 'srjudge_test', 'srkgo_test', 'srmask_test',
                      'srsongs_test', 'srtimestretch_test', 'srui_test', 'srwater_test')
    }

    Write-Host ''
    $buildArgs = @('--build', $buildDirPath, '--config', $buildConfigName, '--parallel', [string]$jobs)
    if ($buildAll) {
        Write-Host ("[2/3] Building all CMake targets ({0}, {1} jobs)..." -f $buildConfigName, $jobs)
    } else {
        Write-Host ("[2/3] Building {0} targets ({0}, {1} jobs)..." -f $buildConfigName, $jobs)
        Write-Host ("      " + ($targets -join ' '))
        $buildArgs += '--target'
        $buildArgs += $targets
    }
    & $cmake @buildArgs
    $rc = $LASTEXITCODE
    if ($null -eq $rc) { $rc = 0 }
    if ($rc -ne 0) { throw "CMake build failed (exit $rc)" }

    Write-Host ''
    Write-Host '[3/3] Checking output executables...'
    $exeOutDir = Join-Path $buildDirPath $buildConfigName
    $expectedExes = @('srplayer.exe', 'srimport.exe', 'srvalidate.exe', 'srreplay.exe', 'srchart.exe', 'srdfm.exe', 'srkgo.exe')
    $missing = @()
    foreach ($exe in $expectedExes) {
        $p = Join-Path $exeOutDir $exe
        if (-not (Test-Path -LiteralPath $p -PathType Leaf)) { $missing += $p }
    }
    if ($missing.Count -gt 0) {
        $msg = "[ERROR] Missing expected output:`r`n"
        foreach ($m in $missing) { $msg += "  $m`r`n" }
        throw $msg.TrimEnd()
    }
    foreach ($exe in $expectedExes) {
        Write-Host ("  " + (Join-Path $exeOutDir $exe))
    }
    $resolvedPlayer = Resolve-SrplayerExe -Root $rootFull -Config $config -Key 'SRPLAYER_EXE' -ExeName 'srplayer.exe'
    $resolvedImporter = Resolve-SrplayerExe -Root $rootFull -Config $config -Key 'SRIMPORT_EXE' -ExeName 'srimport.exe'
    if (-not ($resolvedPlayer -ieq (Join-Path $exeOutDir 'srplayer.exe'))) {
        Write-Host ("  SRPLAYER_EXE=" + $resolvedPlayer)
    }
    if (-not ($resolvedImporter -ieq (Join-Path $exeOutDir 'srimport.exe'))) {
        Write-Host ("  SRIMPORT_EXE=" + $resolvedImporter)
    }
    Write-Host ''
    Write-Host 'Build succeeded.'
    $exitCode = 0
} catch {
    Write-Host ("错误: " + $_.Exception.Message) -ForegroundColor Red
    $exitCode = 1
} finally {
    Pop-Location
}
exit $exitCode
