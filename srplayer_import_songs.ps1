# srplayer_import_songs.ps1 - import original songs into SONGS_DIR using srimport.
# Reads GAME_DIR / SONGS_DIR / SRIMPORT_EXE from srplayer.env + srplayer.env.example.
# Compatible with Windows PowerShell 5.1 and PowerShell 7.

$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $false
$root = $PSScriptRoot
. (Join-Path $root 'srplayer_common.ps1')

function Show-ImportUsage {
    Write-Host @'
srplayer_import_songs - 从原版游戏目录导入歌曲包到 SONGS_DIR

用法：
  .\srplayer_import_songs.bat --list
  .\srplayer_import_songs.bat --all [--force] [--language zh]
  .\srplayer_import_songs.bat --songs SR01,SR02 [--force] [--language zh]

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
if (-not ($actionList -or $actionAll -or $requested.Count -gt 0)) {
    Show-ImportUsage
    exit 1
}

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
               "请运行 srplayer_config.bat 设置 GAME_DIR，或准备默认位置 archive\Symphonic Rain。")
    }

    $raw = & $importerExe --list-songs --game $gameDir
    $listRc = $LASTEXITCODE
    if ($null -eq $listRc) { $listRc = 0 }
    if ($listRc -ne 0) {
        throw "srimport --list-songs 失败 (exit $listRc)"
    }
    $available = @()
    foreach ($line in @($raw)) {
        $text = ([string]$line).Trim()
        if ($text -ne '') { $available += $text }
    }
    $available = @($available | Sort-Object -Unique)
    if ($available.Count -eq 0) {
        throw "原版游戏目录中没有可导入曲目: $gameDir"
    }

    if ($actionList) {
        Write-Host ("歌曲目录: {0}" -f $songsFull)
        Write-Host ("原版游戏目录: {0}" -f $gameDir)
        Write-Host ("可导入曲目 ({0}):" -f $available.Count)
        foreach ($id in $available) {
            $target = Join-Path $songsFull $id
            $status = '未导入'
            if (Test-Path -LiteralPath (Join-Path $target 'song.json') -PathType Leaf) {
                $status = '已导入'
            } elseif (Test-Path -LiteralPath $target) {
                $status = '目录存在但无 song.json'
            }
            Write-Host ("  {0,-6} {1}" -f $id, $status)
        }
        $localOthers = @()
        if (Test-Path -LiteralPath $songsFull -PathType Container) {
            foreach ($d in (Get-ChildItem -LiteralPath $songsFull -Directory | Sort-Object Name)) {
                if (Test-Path -LiteralPath (Join-Path $d.FullName 'song.json') -PathType Leaf) {
                    if ($available -notcontains $d.Name) { $localOthers += $d.Name }
                }
            }
        }
        if ($localOthers.Count -gt 0) {
            Write-Host ("其他本地曲目: {0}" -f ($localOthers -join ', '))
        }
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
        if ($targets.Count -eq 0) {
            throw '没有指定要导入的曲目'
        }

        if (-not (Test-Path -LiteralPath $songsFull -PathType Container)) {
            [void](New-Item -ItemType Directory -Path $songsFull -Force)
        }

        $imported = 0
        $skipped = 0
        $failed = @()
        $total = $targets.Count
        $index = 0
        foreach ($id in $targets) {
            $index++
            $target = Join-Path $songsFull $id
            $hasPackage = Test-Path -LiteralPath (Join-Path $target 'song.json') -PathType Leaf
            if ($hasPackage -and -not $force) {
                Write-Host ("[{0}/{1}] {2}: 已导入，跳过（--force 可重导）" -f $index, $total, $id)
                $skipped++
                continue
            }
            if (Test-Path -LiteralPath $target) {
                Write-Host ("[{0}/{1}] {2}: 清理旧目录..." -f $index, $total, $id)
                Remove-Item -LiteralPath $target -Recurse -Force
            }
            Write-Host ("[{0}/{1}] {2}: 导入中..." -f $index, $total, $id)
            & $importerExe --game $gameDir --song $id --out $target --language $language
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
            $exitCode = 1
        } else {
            $exitCode = 0
        }

        try {
            $playerExe = Resolve-SrplayerExe -Root $rootFull -Config $config -Key 'SRPLAYER_EXE' -ExeName 'srplayer.exe'
            Write-Host ''
            Write-Host 'srplayer --list 验证可玩曲目:'
            & $playerExe --list --songs $songsFull
            $playerRc = $LASTEXITCODE
            if ($null -eq $playerRc) { $playerRc = 0 }
            if ($playerRc -ne 0) {
                Write-Host ("srplayer --list 返回非零 (exit {0})，请检查曲目包。" -f $playerRc) -ForegroundColor Yellow
            }
        } catch {
            Write-Host ("未执行 srplayer --list 验证: " + $_.Exception.Message) -ForegroundColor DarkGray
        }
    }
} catch {
    Write-Host ("错误: " + $_.Exception.Message) -ForegroundColor Red
    $exitCode = 1
} finally {
    Pop-Location
}
exit $exitCode
