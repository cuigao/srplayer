# srplayer_start.ps1 - unified launcher for srplayer (development and release layouts).
# Configuration comes from srplayer.env (overrides) + srplayer.env.example (defaults).
# Compatible with Windows PowerShell 5.1 and PowerShell 7.

$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $false
$root = $PSScriptRoot
. (Join-Path $root 'srplayer_common.ps1')

function Show-StartUsage {
    Write-Host @'
srplayer_start - 按 srplayer.env 启动 srplayer

用法：
  .\srplayer_start.bat [选项] [额外 srplayer 参数...]

选项：
  --dry-run       只打印解析后的命令行，不启动
  --no-prompt     找不到原版游戏目录时不交互询问
  --help, -h      显示本帮助

其余参数原样追加到 srplayer 命令行（等价旧脚本的 %*）。
配置：srplayer.env（由 srplayer_config.bat 生成/修改），默认值来自 srplayer.env.example。
可用环境变量 SRPLAYER_ENV_FILE 指定另一个 env 文件。
'@
}

$dryRun = $false
$noPrompt = $false
$showHelp = $false
$forwardArgs = New-Object 'System.Collections.Generic.List[string]'
foreach ($a in $args) {
    $s = [string]$a
    $low = $s.ToLowerInvariant()
    if ($low -eq '--dry-run' -or $low -eq '-dryrun') {
        $dryRun = $true
        continue
    }
    if ($low -eq '--no-prompt' -or $low -eq '-noprompt') {
        $noPrompt = $true
        continue
    }
    if ($low -eq '--help' -or $low -eq '-h' -or $low -eq '/?') {
        $showHelp = $true
        continue
    }
    $forwardArgs.Add($s)
}

if ($showHelp) {
    Show-StartUsage
    exit 0
}

$exitCode = 1
$rootFull = [System.IO.Path]::GetFullPath($root)
Push-Location -LiteralPath $rootFull
try {
    $envPath = Get-SrplayerEnvPath -Root $rootFull
    $config = Get-SrplayerConfig -Root $rootFull -EnvPath $envPath

    $playerExe = Resolve-SrplayerExe -Root $rootFull -Config $config -Key 'SRPLAYER_EXE' -ExeName 'srplayer.exe'
    $ui = Resolve-SrplayerUiPack -Root $rootFull -Config $config

    if ($ui.Specified) {
        $uiJson = Join-Path $ui.FullPath 'ui.json'
        if (-not (Test-Path -LiteralPath $uiJson -PathType Leaf)) {
            $autoImport = ConvertTo-SrplayerBool ([string]$config['AUTO_IMPORT_UI'])
            if (-not $autoImport) {
                throw ("找不到 UI 包: $uiJson`r`n可运行 srplayer_config.bat 选择 default，或设置 AUTO_IMPORT_UI=1 并从本地原版游戏导入：`r`n" +
                       "  srimport --ui --game `"<GAME_DIR>`" --out `"$($ui.FullPath)`"")
            }
            $importerExe = Resolve-SrplayerExe -Root $rootFull -Config $config -Key 'SRIMPORT_EXE' -ExeName 'srimport.exe'
            $gameDir = Resolve-SrplayerGameDir -Root $rootFull -EnvPath $envPath -Config $config -NoPrompt:$noPrompt -Persist
            if ([string]::IsNullOrWhiteSpace($gameDir)) {
                throw ("找不到原版游戏目录，无法导入 UI 包: $uiJson`r`n" +
                       "请运行 srplayer_config.bat 设置 GAME_DIR，或手动导入：`r`n" +
                       "  `"$importerExe`" --ui --game `"<GAME_DIR>`" --out `"$($ui.FullPath)`"")
            }
            Write-Host "原版 UI 包仅保存在本地；正在从 $gameDir 导入一次到 $($ui.FullPath) ..."
            & $importerExe --ui --game $gameDir --out $ui.FullPath
            $importRc = $LASTEXITCODE
            if ($null -eq $importRc) { $importRc = 0 }
            if ($importRc -ne 0) {
                throw "srimport 导入 UI 失败 (exit $importRc)"
            }
            if (-not (Test-Path -LiteralPath $uiJson -PathType Leaf)) {
                throw "srimport 执行完成但仍未找到 $uiJson"
            }
        }
    }

    # Friendly hint when the configured song library is missing or has no playable packages.
    $songsCheckValue = ([string]$config['SONGS_DIR']).Trim()
    $hasSongsOverride = $false
    foreach ($a in $forwardArgs) {
        if ($a -ieq '--songs') { $hasSongsOverride = $true; break }
    }
    if (-not $hasSongsOverride -and $songsCheckValue -ne '') {
        $songsCheckFull = Resolve-SrplayerPath -Root $rootFull -Value $songsCheckValue
        $hasSongs = $false
        if (Test-Path -LiteralPath $songsCheckFull -PathType Container) {
            foreach ($d in (Get-ChildItem -LiteralPath $songsCheckFull -Directory)) {
                if (Test-Path -LiteralPath (Join-Path $d.FullName 'song.json') -PathType Leaf) {
                    $hasSongs = $true
                    break
                }
            }
        }
        if (-not $hasSongs) {
            Write-Host ("提示: 歌曲目录不存在或没有可玩歌曲包(song.json): {0}" -f $songsCheckFull) -ForegroundColor Yellow
            Write-Host '      可运行 srplayer_import_songs.bat --all 从 GAME_DIR 导入原版曲目，或在 srplayer_config.bat 中设置 SONGS_DIR / 复制 data\songs\demo。' -ForegroundColor Yellow
        }
    }

    $argv = New-Object 'System.Collections.Generic.List[string]'

    # Menu-level arguments: passed directly to srplayer (Title/Song Select shell).
    $songsDir = ([string]$config['SONGS_DIR']).Trim()
    if ($songsDir -ne '') {
        $songsFull = Resolve-SrplayerPath -Root $rootFull -Value $songsDir
        $argv.Add('--songs')
        $argv.Add((Get-SrplayerDisplayPath -Root $rootFull -FullPath $songsFull))
    }
    if ($ui.Specified) {
        $argv.Add('--ui')
        $argv.Add($ui.Arg)
    }
    $language = ([string]$config['LANGUAGE']).Trim()
    if ($language -ne '') {
        $argv.Add('--language')
        $argv.Add($language)
    }
    $renderer = ([string]$config['RENDERER']).Trim()
    if ($renderer -ne '') {
        $argv.Add('--renderer')
        $argv.Add($renderer)
    }
    $scaleFilter = ([string]$config['SCALE_FILTER']).Trim()
    if ($scaleFilter -ne '') {
        $argv.Add('--scale-filter')
        $argv.Add($scaleFilter)
    }
    $windowSize = ([string]$config['WINDOW_SIZE']).Trim()
    if ($windowSize -ne '') {
        $argv.Add('--window-size')
        $argv.Add($windowSize)
    }
    if (ConvertTo-SrplayerBool ([string]$config['NO_IMGUI'])) {
        $argv.Add('--no-imgui')
    }

    # Trainer-level arguments must be wrapped in --trainer-arg pairs so the menu
    # shell forwards them to the in-process trainer session.
    $trainerValueFlags = [ordered]@{
        'INPUT_OFFSET_MS'     = '--input-offset-ms'
        'OUTPUT_LATENCY_MS'   = '--output-latency-ms'
        'TIMING'              = '--timing'
        'CLOCK'               = '--clock'
        'HEARTBEAT'           = '--heartbeat'
        'FPS_MODE'            = '--fps-mode'
        'VISUAL'              = '--visual'
        'REORDER_MS'          = '--reorder-ms'
        'JUDGE_PERFECT_MS'    = '--judge-perfect-ms'
        'JUDGE_GREAT_MS'      = '--judge-great-ms'
        'JUDGE_GOOD_MS'       = '--judge-good-ms'
        'JUDGE_SCAN_PAD_MS'   = '--judge-scan-pad-ms'
        'MUSIC_VOLUME'        = '--music-volume'
        'SAMPLE_VOLUME'       = '--sample-volume'
        'SPEED'               = '--speed'
    }
    foreach ($key in $trainerValueFlags.Keys) {
        $value = ([string]$config[$key]).Trim()
        if ($value -eq '') { continue }
        $argv.Add('--trainer-arg')
        $argv.Add($trainerValueFlags[$key])
        $argv.Add('--trainer-arg')
        $argv.Add($value)
    }

    $startPhase = ([string]$config['START_PHASE_MS']).Trim()
    if ($startPhase -ne '') {
        $argv.Add('--trainer-arg')
        $argv.Add('--start-phase-ms')
        $argv.Add('--trainer-arg')
        $argv.Add($startPhase)
    } else {
        $lock = ([string]$config['LOCK_START_PHASE']).Trim().ToLowerInvariant()
        if ($lock -eq '1' -or $lock -eq 'true' -or $lock -eq 'yes' -or $lock -eq 'on') {
            $argv.Add('--trainer-arg')
            $argv.Add('--lock-start-phase')
        } elseif ($lock -eq '0' -or $lock -eq 'false' -or $lock -eq 'no' -or $lock -eq 'off') {
            $argv.Add('--trainer-arg')
            $argv.Add('--no-lock-start-phase')
        }
    }

    if (ConvertTo-SrplayerBool ([string]$config['HAND_HINTS'])) {
        $argv.Add('--trainer-arg')
        $argv.Add('--hand-hints')
    }
    if (ConvertTo-SrplayerBool ([string]$config['NO_AUDIO'])) {
        $argv.Add('--trainer-arg')
        $argv.Add('--no-audio')
    }

    $extra = [string]$config['EXTRA_ARGS']
    if ($extra.Trim() -ne '') {
        $tokens = Split-SrplayerArgs -Text $extra
        foreach ($t in $tokens) {
            if ($null -ne $t) { $argv.Add([string]$t) }
        }
    }
    foreach ($a in $forwardArgs) {
        $argv.Add($a)
    }

    [string[]]$argArray = $argv.ToArray()

    if ($dryRun) {
        $layout = ([string]$config['LAYOUT']).Trim()
        if ($layout -eq '') { $layout = 'auto' }
        Write-Host "layout=$layout"
        Write-Host "srplayer_exe=$playerExe"
        if ($ui.Specified) {
            Write-Host "ui_pack=$($ui.Arg) -> $($ui.FullPath)"
        } else {
            Write-Host 'ui_pack=(未设置，使用 srplayer 默认)'
        }
        $formatted = New-Object 'System.Collections.Generic.List[string]'
        $formatted.Add((Format-SrplayerArg $playerExe))
        foreach ($a in $argArray) {
            $formatted.Add((Format-SrplayerArg ([string]$a)))
        }
        Write-Host ("[dry-run] cwd=$rootFull")
        Write-Host ("[dry-run] " + ($formatted.ToArray() -join ' '))
        $exitCode = 0
    } else {
        & $playerExe @argArray
        $rc = $LASTEXITCODE
        if ($null -eq $rc) { $rc = 0 }
        $exitCode = [int]$rc
    }
} catch {
    Write-Host ("错误: " + $_.Exception.Message) -ForegroundColor Red
    $exitCode = 1
} finally {
    Pop-Location
}
exit $exitCode
