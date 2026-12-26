# srplayer_import_songs.ps1 - import original songs into SONGS_DIR using srimport.
# Reads GAME_DIR / SONGS_DIR / SRIMPORT_EXE from srplayer.env + srplayer.env.example.
# No arguments: interactive menu. With options: non-interactive mode.
# Compatible with Windows PowerShell 5.1 and PowerShell 7.

$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $false
$root = $PSScriptRoot
. (Join-Path $root 'srplayer_common.ps1')

function Show-ImportUsage {
    Write-Host @'
srplayer_import_songs - 从原版游戏目录导入歌曲包到 SONGS_DIR

用法：
  .\srplayer_import_songs.bat                      # 无参数：交互式菜单
  .\srplayer_import_songs.bat --list
  .\srplayer_import_songs.bat --all [--force] [--language zh]
  .\srplayer_import_songs.bat --songs SR01,SR02 [--force] [--language zh]

交互模式（无参数）：
  先解析/询问 GAME_DIR，显示曲目编号与导入状态，再选择：
  导入全部未导入曲目 / 选择曲目导入 / 强制重新导入 /
  修改 GAME_DIR / 修改 SONGS_DIR / 退出。

选项：
  --list, -List          只列出原版可导入曲目及是否已导入
  --all, -All            导入全部可导入曲目
  --songs <IDs>          导入指定曲目（逗号或空格分隔，可重复指定）
  --force, -Force        目标已有 song.json 时也删除旧目录并重新导入
  --language <code>      传给 srimport 的语言（默认 zh）
  --no-prompt            找不到原版游戏目录时不交互询问
  --help, -h             显示本帮助

从 srplayer.env / srplayer.env.example 读取：
  GAME_DIR（原版游戏目录，含 Game.pak；找不到时会询问一次并写回 env）、
  SONGS_DIR（目标歌曲根目录，默认 data\songs）、
  SRIMPORT_EXE（留空按布局自动解析）。
已有 song.json 的曲目默认跳过；目录不完整会自动清理后重导。
导入的歌曲属于本地内容，不会进入 git，也不随 srplayer_release 打包。
'@
}

function Get-SrplayerSongIds {
    param([string]$ImporterExe, [string]$GameDir)
    $raw = & $ImporterExe --list-songs --game $GameDir
    $rc = $LASTEXITCODE
    if ($null -eq $rc) { $rc = 0 }
    if ($rc -ne 0) { throw "srimport --list-songs 失败 (exit $rc)" }
    $ids = @()
    foreach ($line in @($raw)) {
        $text = ([string]$line).Trim()
        if ($text -ne '') { $ids += $text }
    }
    return @($ids | Sort-Object -Unique)
}

function Get-SrplayerLocalSongNames {
    param([string]$SongsFull, [string[]]$Available)
    $names = @()
    if (Test-Path -LiteralPath $SongsFull -PathType Container) {
        foreach ($d in (Get-ChildItem -LiteralPath $SongsFull -Directory | Sort-Object Name)) {
            if (Test-Path -LiteralPath (Join-Path $d.FullName 'song.json') -PathType Leaf) {
                if ($Available -notcontains $d.Name) { $names += $d.Name }
            }
        }
    }
    return @($names)
}

function Show-SrplayerSongStatus {
    param([string[]]$Available, [string]$SongsFull, [string]$GameDir)
    Write-Host ("歌曲目录: {0}" -f $SongsFull)
    Write-Host ("原版游戏目录: {0}" -f $GameDir)
    Write-Host ("可导入曲目 ({0}):" -f $Available.Count)
    $index = 0
    foreach ($id in $Available) {
        $index++
        $target = Join-Path $SongsFull $id
        $status = '未导入'
        if (Test-Path -LiteralPath (Join-Path $target 'song.json') -PathType Leaf) {
            $status = '已导入'
        } elseif (Test-Path -LiteralPath $target) {
            $status = '目录存在但无 song.json'
        }
        Write-Host ("  [{0,2}] {1,-6} {2}" -f $index, $id, $status)
    }
    $others = @(Get-SrplayerLocalSongNames -SongsFull $SongsFull -Available $Available)
    if ($others.Count -gt 0) {
        Write-Host ("其他本地曲目: {0}" -f ($others -join ', '))
    }
}

function Set-SrplayerEnvKey {
    param([string]$Root, [string]$EnvPath, [string]$Key, [string]$Value)
    $values = Get-SrplayerConfig -Root $Root -EnvPath $EnvPath
    $values[$Key] = $Value
    Write-SrplayerEnvFile -ExamplePath (Get-SrplayerExamplePath -Root $Root) -EnvPath $EnvPath -Values $values
}

function Resolve-SrplayerSongSelection {
    param([string]$Text, [string[]]$Available, [switch]$AllowAll)
    $result = New-Object 'System.Collections.Generic.List[string]'
    if ([string]::IsNullOrWhiteSpace($Text)) { return @() }
    $tokens = @($Text -split '[,\s]+' | Where-Object { $_ -ne '' })
    foreach ($tok in $tokens) {
        if ($AllowAll -and $tok.ToLowerInvariant() -eq 'all') {
            foreach ($id in $Available) {
                if (-not $result.Contains($id)) { $result.Add($id) }
            }
            continue
        }
        if ($tok -match '^\d+$') {
            $idx = [int]$tok
            if ($idx -lt 1 -or $idx -gt $Available.Count) {
                throw "编号超出范围: $tok（有效 1..$($Available.Count)）"
            }
            $id = $Available[$idx - 1]
            if (-not $result.Contains($id)) { $result.Add($id) }
            continue
        }
        $match = $null
        foreach ($id in $Available) {
            if ($id -ieq $tok) { $match = $id; break }
        }
        if ($null -eq $match) {
            throw ("找不到曲目: {0}（可选: {1}）" -f $tok, ($Available -join ', '))
        }
        if (-not $result.Contains($match)) { $result.Add($match) }
    }
    return @($result.ToArray())
}

function Invoke-SrplayerSongImport {
    param(
        [string[]]$Targets,
        [string]$ImporterExe,
        [string]$GameDir,
        [string]$SongsFull,
        [string]$PlayerExe,
        [bool]$Force,
        [string]$Language,
        [bool]$ShowValidation
    )
    $failed = @()
    $imported = 0
    $skipped = 0
    if ($null -eq $Targets) { $Targets = @() }
    if ($Targets.Count -eq 0) {
        Write-Host '没有选择要导入的曲目。'
        return @{ Imported = 0; Skipped = 0; Failed = @() }
    }
    if (-not (Test-Path -LiteralPath $SongsFull -PathType Container)) {
        [void](New-Item -ItemType Directory -Path $SongsFull -Force)
    }
    $total = $Targets.Count
    $index = 0
    foreach ($id in $Targets) {
        $index++
        $target = Join-Path $SongsFull $id
        $hasPackage = Test-Path -LiteralPath (Join-Path $target 'song.json') -PathType Leaf
        if ($hasPackage -and -not $Force) {
            Write-Host ("[{0}/{1}] {2}: 已导入，跳过（--force 可重导）" -f $index, $total, $id)
            $skipped++
            continue
        }
        if (Test-Path -LiteralPath $target) {
            Write-Host ("[{0}/{1}] {2}: 清理旧目录..." -f $index, $total, $id)
            Remove-Item -LiteralPath $target -Recurse -Force
        }
        Write-Host ("[{0}/{1}] {2}: 导入中..." -f $index, $total, $id)
        & $ImporterExe --game $GameDir --song $id --out $target --language $Language | Out-Host
        $rc = $LASTEXITCODE
        if ($null -eq $rc) { $rc = 0 }
        if ($rc -ne 0 -or -not (Test-Path -LiteralPath (Join-Path $target 'song.json') -PathType Leaf)) {
            Write-Host ("  {0} 导入失败 (exit {1})" -f $id, $rc) -ForegroundColor Red
            $failed += $id
        } else {
            Write-Host ("  {0} 完成" -f $id) -ForegroundColor Green
            $imported++
        }
    }
    Write-Host ''
    Write-Host ("导入结果: 新导入 {0}，跳过 {1}，失败 {2}" -f $imported, $skipped, $failed.Count)
    if ($failed.Count -gt 0) {
        Write-Host ("失败曲目: {0}" -f ($failed -join ', ')) -ForegroundColor Red
    }
    if ($ShowValidation -and -not [string]::IsNullOrWhiteSpace($PlayerExe)) {
        try {
            Write-Host ''
            Write-Host 'srplayer --list 验证可玩曲目:'
            & $PlayerExe --list --songs $SongsFull | Out-Host
            $prc = $LASTEXITCODE
            if ($null -eq $prc) { $prc = 0 }
            if ($prc -ne 0) {
                Write-Host ("srplayer --list 返回非零 (exit {0})，请检查曲目包。" -f $prc) -ForegroundColor Yellow
            }
        } catch {
            Write-Host ("未执行 srplayer --list 验证: " + $_.Exception.Message) -ForegroundColor DarkGray
        }
    }
    return @{ Imported = $imported; Skipped = $skipped; Failed = $failed }
}

$actionList = $false
$actionAll = $false
$requested = New-Object 'System.Collections.Generic.List[string]'
$force = $false
$language = 'zh'
$noPrompt = $false
$showHelp = $false

$argList = @($args)
for ($i = 0; $i -lt $argList.Count; $i++) {
    $a = [string]$argList[$i]
    $low = $a.ToLowerInvariant()
    if ($low -eq '--list' -or $low -eq '-list') {
        $actionList = $true
    } elseif ($low -eq '--all' -or $low -eq '-all') {
        $actionAll = $true
    } elseif ($low -eq '--songs' -or $low -eq '-songs') {
        if ($i + 1 -ge $argList.Count) {
            Write-Host '错误: --songs 需要一个参数' -ForegroundColor Red
            exit 1
        }
        $i++
        foreach ($token in ([string]$argList[$i] -split '[,\s]+')) {
            if ($token.Trim() -ne '') { $requested.Add($token.Trim()) }
        }
    } elseif ($low -eq '--force' -or $low -eq '-force') {
        $force = $true
    } elseif ($low -eq '--language' -or $low -eq '-language') {
        if ($i + 1 -ge $argList.Count) {
            Write-Host '错误: --language 需要一个参数' -ForegroundColor Red
            exit 1
        }
        $i++
        $language = ([string]$argList[$i]).Trim()
        if ($language -eq '') {
            Write-Host '错误: --language 不能为空' -ForegroundColor Red
            exit 1
        }
    } elseif ($low -eq '--no-prompt' -or $low -eq '-noprompt') {
        $noPrompt = $true
    } elseif ($low -eq '--help' -or $low -eq '-h' -or $low -eq '/?') {
        $showHelp = $true
    } else {
        Write-Host "未知选项: $a" -ForegroundColor Red
        Write-Host ''
        Show-ImportUsage
        exit 1
    }
}

if ($showHelp) {
    Show-ImportUsage
    exit 0
}

$interactive = -not ($actionList -or $actionAll -or $requested.Count -gt 0)

$exitCode = 1
$rootFull = [System.IO.Path]::GetFullPath($root)
Push-Location -LiteralPath $rootFull
try {
    $envPath = Get-SrplayerEnvPath -Root $rootFull
    $config = Get-SrplayerConfig -Root $rootFull -EnvPath $envPath

    $songsValue = ([string]$config['SONGS_DIR']).Trim()
    if ($songsValue -eq '') { $songsValue = 'data\songs' }
    $songsFull = Resolve-SrplayerPath -Root $rootFull -Value $songsValue

    $importerExe = Resolve-SrplayerExe -Root $rootFull -Config $config -Key 'SRIMPORT_EXE' -ExeName 'srimport.exe'
    $gameDir = Resolve-SrplayerGameDir -Root $rootFull -EnvPath $envPath -Config $config -NoPrompt:$noPrompt -Persist
    if ([string]::IsNullOrWhiteSpace($gameDir)) {
        throw ("未找到原版游戏目录（Game.pak），无法导入歌曲。`r`n" +
               "请运行 srplayer_config.bat 设置 GAME_DIR，或准备默认位置 ..\Symphonic Rain（旧位置 archive\Symphonic Rain 亦可）。")
    }

    $playerExe = ''
    try {
        $playerExe = Resolve-SrplayerExe -Root $rootFull -Config $config -Key 'SRPLAYER_EXE' -ExeName 'srplayer.exe'
    } catch {
        $playerExe = ''
    }

    if ($interactive) {
        $exitCode = 0
        while ($true) {
            $available = @(Get-SrplayerSongIds -ImporterExe $importerExe -GameDir $gameDir)
            if ($available.Count -eq 0) {
                throw "原版游戏目录中没有可导入曲目: $gameDir"
            }
            Write-Host ''
            Show-SrplayerSongStatus -Available $available -SongsFull $songsFull -GameDir $gameDir
            Write-Host ''
            Write-Host '操作：'
            Write-Host '  [1] 导入全部未导入曲目'
            Write-Host '  [2] 选择曲目导入（输入编号或曲目 ID）'
            Write-Host '  [3] 强制重新导入（输入编号/曲目 ID 或 all）'
            Write-Host '  [4] 修改原版游戏目录 GAME_DIR'
            Write-Host '  [5] 修改歌曲输出目录 SONGS_DIR'
            Write-Host '  [0] 退出'
            $ans = Read-Host '请选择操作 [0-5]'
            if ($null -eq $ans) { Write-Host ''; break }
            $choice = ([string]$ans).Trim().ToLowerInvariant()
            if ($choice -eq '' -or $choice -eq '0' -or $choice -eq 'q') {
                break
            } elseif ($choice -eq '1') {
                $missingTargets = @()
                foreach ($id in $available) {
                    $pkg = Join-Path (Join-Path $songsFull $id) 'song.json'
                    if (-not (Test-Path -LiteralPath $pkg -PathType Leaf)) { $missingTargets += $id }
                }
                if ($missingTargets.Count -eq 0) {
                    Write-Host '全部曲目均已导入。'
                } else {
                    [void](Invoke-SrplayerSongImport -Targets $missingTargets -ImporterExe $importerExe `
                        -GameDir $gameDir -SongsFull $songsFull -PlayerExe $playerExe `
                        -Force $false -Language $language -ShowValidation $true)
                }
            } elseif ($choice -eq '2' -or $choice -eq '3') {
                $isForce = ($choice -eq '3')
                if ($isForce) {
                    $prompt = '输入要强制重导的编号或曲目 ID（如 1,3,5；all=全部；直接回车取消）'
                } else {
                    $prompt = '输入要导入的编号或曲目 ID（如 1,3,5 或 SR01,SR02；直接回车取消）'
                }
                $selText = Read-Host $prompt
                if ($null -eq $selText -or ([string]$selText).Trim() -eq '') {
                    continue
                }
                try {
                    $sel = @(Resolve-SrplayerSongSelection -Text ([string]$selText) -Available $available -AllowAll:$isForce)
                } catch {
                    Write-Host ("输入无效: " + $_.Exception.Message) -ForegroundColor Yellow
                    continue
                }
                if ($sel.Count -eq 0) {
                    Write-Host '未选择曲目。'
                } else {
                    [void](Invoke-SrplayerSongImport -Targets $sel -ImporterExe $importerExe `
                        -GameDir $gameDir -SongsFull $songsFull -PlayerExe $playerExe `
                        -Force $isForce -Language $language -ShowValidation $true)
                }
            } elseif ($choice -eq '4') {
                Write-Host ("当前 GAME_DIR: {0} -> {1}" -f ([string]$config['GAME_DIR']), $gameDir)
                $newPath = Read-Host '输入新的原版游戏目录（含 Game.pak，回车保留当前）'
                if ($null -ne $newPath -and ([string]$newPath).Trim() -ne '') {
                    $entered = Remove-SrplayerOuterQuotes ([string]$newPath)
                    $full = Resolve-SrplayerPath -Root $rootFull -Value $entered
                    if (Test-Path -LiteralPath (Join-Path $full 'Game.pak') -PathType Leaf) {
                        $stored = Get-SrplayerDisplayPath -Root $rootFull -FullPath $full
                        Set-SrplayerEnvKey -Root $rootFull -EnvPath $envPath -Key 'GAME_DIR' -Value $stored
                        $config['GAME_DIR'] = $stored
                        $gameDir = $full
                        Write-Host ("已保存 GAME_DIR={0} 到 {1}" -f $stored, $envPath) -ForegroundColor Green
                    } else {
                        Write-Host ("该目录下没有 Game.pak: {0}" -f $full) -ForegroundColor Yellow
                    }
                }
            } elseif ($choice -eq '5') {
                Write-Host ("当前 SONGS_DIR: {0} -> {1}" -f ([string]$config['SONGS_DIR']), $songsFull)
                $newDir = Read-Host '输入新的歌曲输出目录（相对脚本根或绝对路径；d=默认 data\songs；回车保留）'
                if ($null -ne $newDir -and ([string]$newDir).Trim() -ne '') {
                    $entered = ([string]$newDir).Trim()
                    if ($entered -ieq 'd') { $entered = 'data\songs' }
                    $entered = Remove-SrplayerOuterQuotes $entered
                    if ($entered -ne '') {
                        $full = Resolve-SrplayerPath -Root $rootFull -Value $entered
                        $stored = Get-SrplayerDisplayPath -Root $rootFull -FullPath $full
                        Set-SrplayerEnvKey -Root $rootFull -EnvPath $envPath -Key 'SONGS_DIR' -Value $stored
                        $config['SONGS_DIR'] = $stored
                        $songsFull = $full
                        Write-Host ("已保存 SONGS_DIR={0} 到 {1}" -f $stored, $envPath) -ForegroundColor Green
                    }
                }
            } else {
                Write-Host ("无效选择: {0}，请输入 0-5。" -f $choice) -ForegroundColor Yellow
            }
        }
    } else {
        $available = @(Get-SrplayerSongIds -ImporterExe $importerExe -GameDir $gameDir)
        if ($available.Count -eq 0) {
            throw "原版游戏目录中没有可导入曲目: $gameDir"
        }
        if ($actionList) {
            Show-SrplayerSongStatus -Available $available -SongsFull $songsFull -GameDir $gameDir
            $exitCode = 0
        } else {
            $targets = @()
            if ($actionAll) { $targets = @($available) }
            $canonical = @{}
            foreach ($id in $available) { $canonical[$id.ToLowerInvariant()] = $id }
            foreach ($req in $requested) {
                $key = $req.ToLowerInvariant()
                if (-not $canonical.ContainsKey($key)) {
                    throw ("游戏目录中找不到曲目: {0}`r`n可选: {1}" -f $req, ($available -join ', '))
                }
                $id = $canonical[$key]
                if ($targets -notcontains $id) { $targets += $id }
            }
            if ($targets.Count -eq 0) { throw '没有指定要导入的曲目' }
            $result = Invoke-SrplayerSongImport -Targets $targets -ImporterExe $importerExe `
                -GameDir $gameDir -SongsFull $songsFull -PlayerExe $playerExe `
                -Force $force -Language $language -ShowValidation $true
            if ($result.Failed.Count -gt 0) { $exitCode = 1 } else { $exitCode = 0 }
        }
    }
} catch {
    Write-Host ("错误: " + $_.Exception.Message) -ForegroundColor Red
    $exitCode = 1
} finally {
    Pop-Location
}
exit $exitCode
