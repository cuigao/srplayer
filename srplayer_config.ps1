# srplayer_config.ps1 - interactive editor for srplayer.env (Quick / Full modes).
# Compatible with Windows PowerShell 5.1 and PowerShell 7.

$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $false
$root = $PSScriptRoot
. (Join-Path $root 'srplayer_common.ps1')

function Show-ConfigUsage {
    Write-Host @'
srplayer_config - 交互式更新 srplayer.env

用法：
  .\srplayer_config.bat [--quick | --full | --show]

选项：
  --quick, -Quick   跳过模式选择，直接进入 Quick 常用项
  --full, -Full     跳过模式选择，直接进入 Full 全部项
  --show, -Show     打印当前有效配置和解析结果后退出（不修改）
  --help, -h        显示本帮助

Quick 项：UI、语言、延时/同步、显示后端等常用参数。
Full 项：全部配置（路径/构建/启动/延时/时机/判定/音量/其他）。
环境变量 SRPLAYER_ENV_FILE 可指定另一个 env 文件（测试/多套配置）。
'@
}

$forceMode = ''
$showOnly = $false
$showHelp = $false
foreach ($a in $args) {
    $low = ([string]$a).ToLowerInvariant()
    if ($low -eq '--quick' -or $low -eq '-quick') { $forceMode = 'quick'; continue }
    if ($low -eq '--full' -or $low -eq '-full') { $forceMode = 'full'; continue }
    if ($low -eq '--show' -or $low -eq '-show') { $showOnly = $true; continue }
    if ($low -eq '--help' -or $low -eq '-h' -or $low -eq '/?') { $showHelp = $true; continue }
    Write-Host "未知选项: $a" -ForegroundColor Red
    Show-ConfigUsage
    exit 1
}
if ($showHelp) {
    Show-ConfigUsage
    exit 0
}

try {
    $rootFull = [System.IO.Path]::GetFullPath($root)
    $examplePath = Get-SrplayerExamplePath -Root $rootFull
    if (-not (Test-Path -LiteralPath $examplePath -PathType Leaf)) {
        throw "缺少默认配置模板: $examplePath"
    }
    $envPath = Get-SrplayerEnvPath -Root $rootFull
    $schema = @(Get-SrplayerSchema)
    $defaults = Read-SrplayerEnvFile -Path $examplePath
    $initial = Get-SrplayerConfig -Root $rootFull -EnvPath $envPath

    if ($showOnly) {
        Write-Host ("env_file=$envPath")
        Write-Host ("env_file_exists=" + (Test-Path -LiteralPath $envPath -PathType Leaf))
        foreach ($meta in $schema) {
            $k = $meta['Key']
            Write-Host ("{0}={1}" -f $k, [string]$initial[$k])
        }
        try {
            $player = Resolve-SrplayerExe -Root $rootFull -Config $initial -Key 'SRPLAYER_EXE' -ExeName 'srplayer.exe'
            Write-Host "resolved_player_exe=$player"
        } catch {
            Write-Host "resolved_player_exe=(未找到)"
        }
        $ui = Resolve-SrplayerUiPack -Root $rootFull -Config $initial
        if ($ui.Specified) {
            $exists = Test-Path -LiteralPath (Join-Path $ui.FullPath 'ui.json') -PathType Leaf
            Write-Host ("resolved_ui={0} exists={1}" -f $ui.FullPath, $exists)
        } else {
            Write-Host 'resolved_ui=(未设置)'
        }
        $game = Find-SrplayerGameDir -Root $rootFull -Config $initial
        Write-Host ("resolved_game_dir={0}" -f $game.Path)
        exit 0
    }

    if ($forceMode -eq '') {
        for (;;) {
            $existsText = '尚不存在（保存后生成）'
            if (Test-Path -LiteralPath $envPath -PathType Leaf) { $existsText = '已存在' }
            Write-Host ''
            Write-Host 'srplayer 配置' -ForegroundColor Cyan
            Write-Host ("模板: {0}" -f $examplePath)
            Write-Host ("目标: {0} ({1})" -f $envPath, $existsText)
            Write-Host ''
            Write-Host '请选择模式：'
            Write-Host '  [1] Quick  常用参数（UI、语言、延时、显示）'
            Write-Host '  [2] Full   全部参数（路径/构建/启动/延时/时机/判定/音量/其他）'
            Write-Host '  [0] 退出'
            $ans = Read-Host '模式 [1/2/0]'
            if ($null -eq $ans) { Write-Host ''; Write-Host '已退出。'; exit 0 }
            $low = ([string]$ans).Trim().ToLowerInvariant()
            if ($low -eq '' -or $low -eq '0' -or $low -eq 'q' -or $low -eq 'quit' -or $low -eq 'exit') {
                Write-Host '已退出。'
                exit 0
            }
            if ($low -eq '1' -or $low -eq 'quick') { $forceMode = 'quick'; break }
            if ($low -eq '2' -or $low -eq 'full') { $forceMode = 'full'; break }
            Write-Host '请输入 1、2 或 0。' -ForegroundColor Yellow
        }
    }

    $items = @()
    if ($forceMode -eq 'quick') {
        foreach ($m in $schema) { if ($m['Quick']) { $items += $m } }
    } else {
        $items = @($schema)
    }

    $values = [ordered]@{}
    foreach ($k in $initial.Keys) { $values[$k] = $initial[$k] }

    $total = $items.Count
    for ($i = 0; $i -lt $total; $i++) {
        $meta = $items[$i]
        $key = $meta['Key']
        $current = [string]$values[$key]
        $default = ''
        if ($defaults.Contains($key)) { $default = [string]$defaults[$key] }

        while ($true) {
            Write-Host ''
            Write-Host ("[{0}/{1}] {2}  ({3})" -f ($i + 1), $total, $key, $meta['Group']) -ForegroundColor Cyan
            Write-Host ("  说明: {0}" -f $meta['Desc'])
            Write-Host ("  当前值: {0}" -f (Format-SrplayerValue $current))
            Write-Host ("  默认值: {0}" -f (Format-SrplayerValue $default))
            $kind = $meta['Kind']
            if ($kind -eq 'choice') {
                Write-Host ("  可选: {0}（或留空）" -f ($meta['Choices'] -join ' / '))
            } elseif ($kind -eq 'bool') {
                Write-Host '  可填: 1 / 0（留空=未设置/默认关闭）'
            } elseif ($kind -eq 'tri') {
                Write-Host '  可填: 1（开启）/ 0（关闭）/ 留空（不传参）'
            } elseif ($kind -eq 'number') {
                $range = ''
                if ($meta.ContainsKey('Min') -and $null -ne $meta['Min']) { $range += " >= $($meta['Min'])" }
                if ($meta.ContainsKey('Max') -and $null -ne $meta['Max']) { $range += " <= $($meta['Max'])" }
                if ($range -ne '') { Write-Host ("  数值范围:{0}；留空=不传参" -f $range) }
                else { Write-Host '  可填数字；留空=不传参' }
            } elseif ($kind -eq 'windowsize') {
                Write-Host '  可填 WxH（如 1280x720）；留空=默认'
            }

            if ($key -eq 'GAME_DIR') {
                $gameFull = ''
                if ($current.Trim() -ne '') {
                    $gameFull = Resolve-SrplayerPath -Root $rootFull -Value $current
                }
                if ($gameFull -ne '' -and (Test-Path -LiteralPath (Join-Path $gameFull 'Game.pak') -PathType Leaf)) {
                    Write-Host ("  检测: 找到 Game.pak ({0})" -f $gameFull) -ForegroundColor DarkGray
                } else {
                    $defaultGame = [System.IO.Path]::GetFullPath((Join-Path (Split-Path $rootFull -Parent) 'Symphonic Rain'))
                    $legacyGame = [System.IO.Path]::GetFullPath((Join-Path $rootFull 'archive\Symphonic Rain'))
                    if (Test-Path -LiteralPath (Join-Path $defaultGame 'Game.pak') -PathType Leaf) {
                        Write-Host '  检测: 当前值未找到 Game.pak；默认位置 ..\Symphonic Rain 可用' -ForegroundColor DarkGray
                    } elseif (Test-Path -LiteralPath (Join-Path $legacyGame 'Game.pak') -PathType Leaf) {
                        Write-Host '  检测: 当前值未找到 Game.pak；旧位置 archive\Symphonic Rain 可用' -ForegroundColor DarkGray
                    } else {
                        Write-Host '  检测: 未找到 Game.pak（导入原版 UI 时会在启动时询问一次）' -ForegroundColor DarkGray
                    }
                }
            } elseif ($key -eq 'SRPLAYER_EXE' -or $key -eq 'SRIMPORT_EXE') {
                $exeName = 'srplayer.exe'
                if ($key -eq 'SRIMPORT_EXE') { $exeName = 'srimport.exe' }
                try {
                    $resolved = Resolve-SrplayerExe -Root $rootFull -Config $values -Key $key -ExeName $exeName
                    Write-Host ("  实际解析: {0}" -f $resolved) -ForegroundColor DarkGray
                } catch {
                    $first = (($_.Exception.Message -split "`r?`n") | Select-Object -First 1)
                    Write-Host ("  实际解析: 未找到（{0}）" -f $first) -ForegroundColor DarkGray
                }
            } elseif ($key -eq 'UI_PACK') {
                $packs = @()
                $uiRoot = Join-Path $rootFull 'assets\ui'
                if (Test-Path -LiteralPath $uiRoot) {
                    foreach ($d in (Get-ChildItem -LiteralPath $uiRoot -Directory | Sort-Object Name)) {
                        $packs += $d.Name
                    }
                }
                if ($packs.Count -gt 0) {
                    Write-Host ("  现有 UI 包: {0}" -f ($packs -join ', ')) -ForegroundColor DarkGray
                }
            }

            $ans = Read-Host '  输入新值（回车保留，d=默认，c=清空，q=放弃）'
            if ($null -eq $ans) { Write-Host ''; Write-Host '已放弃，未写入。'; exit 0 }
            $raw = ([string]$ans).Trim()
            if ($raw -eq '') {
                break
            }
            if ($raw -ieq 'q') {
                Write-Host '已放弃，未写入。'
                exit 0
            }
            if ($raw -ieq 'd') {
                try {
                    $norm = Convert-SrplayerConfigValue -Meta $meta -Value $default
                } catch {
                    Write-Host ("  默认值无效: " + $_.Exception.Message) -ForegroundColor Yellow
                    continue
                }
                $values[$key] = $norm
                $current = $norm
                Write-Host ("  -> {0}" -f (Format-SrplayerValue $norm))
                break
            }
            if ($raw -ieq 'c') {
                $values[$key] = ''
                $current = ''
                Write-Host '  -> (空)'
                break
            }
            try {
                $norm = Convert-SrplayerConfigValue -Meta $meta -Value $raw
            } catch {
                Write-Host ("  输入无效: " + $_.Exception.Message) -ForegroundColor Yellow
                continue
            }
            $values[$key] = $norm
            $current = $norm
            Write-Host ("  -> {0}" -f (Format-SrplayerValue $norm))
            break
        }
    }

    $changes = @()
    foreach ($meta in $schema) {
        $k = $meta['Key']
        $old = [string]$initial[$k]
        $new = [string]$values[$k]
        if ($old -cne $new) { $changes += $k }
    }

    Write-Host ''
    if ($changes.Count -eq 0) {
        Write-Host '没有修改，未写入文件。'
        exit 0
    }
    Write-Host '以下配置有变更：' -ForegroundColor Cyan
    foreach ($k in $changes) {
        Write-Host ("  {0}: {1} -> {2}" -f $k, (Format-SrplayerValue ([string]$initial[$k])), (Format-SrplayerValue ([string]$values[$k])))
    }
    for (;;) {
        $ans = Read-Host ("保存到 $envPath ? [Y/n]")
        if ($null -eq $ans) { $ans = '' }
        $low = ([string]$ans).Trim().ToLowerInvariant()
        if ($low -eq '' -or $low -eq 'y' -or $low -eq 'yes') {
            Write-SrplayerEnvFile -ExamplePath $examplePath -EnvPath $envPath -Values $values
            Write-Host ("已保存: {0}" -f $envPath)
            exit 0
        }
        if ($low -eq 'n' -or $low -eq 'no') {
            Write-Host '已取消，未写入。'
            exit 0
        }
        Write-Host '请输入 y 或 n。' -ForegroundColor Yellow
    }
} catch {
    Write-Host ("错误: " + $_.Exception.Message) -ForegroundColor Red
    exit 1
}
