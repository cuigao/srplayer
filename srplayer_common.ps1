# srplayer_common.ps1 - shared helpers for srplayer_* scripts.
# Dot-source this file from srplayer_start.ps1 / srplayer_config.ps1 / srplayer_build.ps1.
# Compatible with Windows PowerShell 5.1 and PowerShell 7.

$script:SrplayerSchema = @(
    @{ Key = 'LAYOUT'; Group = '目录布局'; Kind = 'choice'; Choices = @('auto', 'dev', 'release'); Quick = $false;
       Desc = '目录布局：auto=自动探测（先开发构建目录再脚本根），dev=开发目录，release=发布目录（exe 平坦在脚本根）' }
    @{ Key = 'SRPLAYER_EXE'; Group = '路径'; Kind = 'exe'; Quick = $false;
       Desc = 'srplayer.exe 路径；留空=按 LAYOUT 自动解析，也可写相对脚本根或绝对路径' }
    @{ Key = 'SRIMPORT_EXE'; Group = '路径'; Kind = 'exe'; Quick = $false;
       Desc = 'srimport.exe 路径；留空=按 LAYOUT 自动解析，导入原版 UI 时使用' }
    @{ Key = 'GAME_DIR'; Group = '路径'; Kind = 'dir'; Quick = $true;
       Desc = '原版游戏目录（含 Game.pak）；默认自动探测上级 Symphonic Rain 与旧位置 archive\\Symphonic Rain，找不到时询问并写回 srplayer.env' }
    @{ Key = 'SONGS_DIR'; Group = '路径'; Kind = 'dir'; Quick = $false;
       Desc = '歌曲包根目录（菜单模式 --songs）' }
    @{ Key = 'UI_PACK'; Group = '路径'; Kind = 'ui'; Quick = $true;
       Desc = 'UI 包：可填 default / original，或相对脚本根的路径；空=不传 --ui' }
    @{ Key = 'RELEASE_DIR'; Group = '发布'; Kind = 'dir'; Quick = $false;
       Desc = '发布输出目录（srplayer_release 使用；默认 release\mainline；每次发布前会清空重建）；相对脚本根或绝对路径' }

    @{ Key = 'BUILD_DIR'; Group = '构建（仅开发目录）'; Kind = 'string'; Quick = $false;
       Desc = 'CMake 构建目录（构建脚本使用）' }
    @{ Key = 'BUILD_CONFIG'; Group = '构建（仅开发目录）'; Kind = 'string'; Quick = $false;
       Desc = 'CMake 构建配置（如 Release / Debug）' }
    @{ Key = 'DEPS_DIR'; Group = '构建（仅开发目录）'; Kind = 'dir'; Quick = $false;
       Desc = '依赖目录（SDL2 / SDL2_image / ImGui / miniaudio，构建脚本使用）' }
    @{ Key = 'CMAKE_EXE'; Group = '构建（仅开发目录）'; Kind = 'exe'; Quick = $false;
       Desc = 'cmake.exe 路径；留空=自动查找 PATH 和 Program Files' }

    @{ Key = 'LANGUAGE'; Group = '启动（菜单级参数）'; Kind = 'string'; Quick = $true;
       Desc = '界面/歌词语言代码（如 zh、en、ja）' }
    @{ Key = 'AUTO_IMPORT_UI'; Group = '启动（菜单级参数）'; Kind = 'bool'; Quick = $true;
       Desc = '所选 UI 包缺少 ui.json 时，是否用 srimport 从 GAME_DIR 自动导入（1/0）' }
    @{ Key = 'RENDERER'; Group = '启动（菜单级参数）'; Kind = 'choice'; Choices = @('sdl', 'gl'); Quick = $true;
       Desc = '渲染后端：sdl 或 gl' }
    @{ Key = 'SCALE_FILTER'; Group = '启动（菜单级参数）'; Kind = 'choice'; Choices = @('bilinear', 'sharp', 'fsr1', 'bicubic'); Quick = $true;
       Desc = 'GL 放大滤镜：bilinear / sharp / fsr1 / bicubic' }
    @{ Key = 'WINDOW_SIZE'; Group = '启动（菜单级参数）'; Kind = 'windowsize'; Quick = $false;
       Desc = '窗口/后缓冲尺寸 WxH（如 1280x720）；空=默认' }
    @{ Key = 'NO_IMGUI'; Group = '启动（菜单级参数）'; Kind = 'bool'; Quick = $false;
       Desc = '是否禁用 ImGui 调试面板（1/0；1=传 --no-imgui）' }

    @{ Key = 'INPUT_OFFSET_MS'; Group = '延时/同步（训练器参数）'; Kind = 'number'; Quick = $true;
       Desc = '输入偏移补偿毫秒；空=不传参，沿用游戏内已保存的设置' }
    @{ Key = 'OUTPUT_LATENCY_MS'; Group = '延时/同步（训练器参数）'; Kind = 'number'; Quick = $true;
       Desc = '输出延迟补偿毫秒（precise 时钟）；空=不传参，默认 0' }
    @{ Key = 'START_PHASE_MS'; Group = '延时/同步（训练器参数）'; Kind = 'number'; Quick = $true;
       Desc = '启动锁相相位偏移毫秒（非空=--start-phase-ms，隐含锁相）；空=不传参' }
    @{ Key = 'LOCK_START_PHASE'; Group = '延时/同步（训练器参数）'; Kind = 'tri'; Quick = $false;
       Desc = '启动锁相开关：空=不传参，1=--lock-start-phase，0=--no-lock-start-phase（START_PHASE_MS 非空时忽略）' }

    @{ Key = 'TIMING'; Group = '时机/判定（训练器参数）'; Kind = 'choice'; Choices = @('legacy', 'precise'); Quick = $false;
       Desc = '计时钟配置：legacy 或 precise；空=默认' }
    @{ Key = 'CLOCK'; Group = '时机/判定（训练器参数）'; Kind = 'choice'; Choices = @('original', 'precise'); Quick = $false;
       Desc = '判定时钟：original 或 precise；空=默认' }
    @{ Key = 'HEARTBEAT'; Group = '时机/判定（训练器参数）'; Kind = 'choice'; Choices = @('legacy5', 'legacy10', 'smooth30', 'render30'); Quick = $false;
       Desc = '30Hz heartbeat 模式：legacy5 / legacy10 / smooth30 / render30；空=默认' }
    @{ Key = 'FPS_MODE'; Group = '时机/判定（训练器参数）'; Kind = 'choice'; Choices = @('full', '30'); Quick = $false;
       Desc = '帧节奏：full 或 30；空=默认' }
    @{ Key = 'VISUAL'; Group = '时机/判定（训练器参数）'; Kind = 'choice'; Choices = @('refresh', 'smooth30'); Quick = $false;
       Desc = '视觉时钟：refresh 或 smooth30；空=默认' }
    @{ Key = 'REORDER_MS'; Group = '时机/判定（训练器参数）'; Kind = 'number'; Min = 0.0; Quick = $false;
       Desc = 'precise 输入重排窗口毫秒（默认 20）；空=不传参' }
    @{ Key = 'JUDGE_PERFECT_MS'; Group = '时机/判定（训练器参数）'; Kind = 'number'; Min = 0.000001; Quick = $false;
       Desc = 'Perfect 判定距离毫秒（默认 13.333）；空=不传参' }
    @{ Key = 'JUDGE_GREAT_MS'; Group = '时机/判定（训练器参数）'; Kind = 'number'; Min = 0.000001; Quick = $false;
       Desc = 'Great 判定距离毫秒（默认 53.333）；空=不传参' }
    @{ Key = 'JUDGE_GOOD_MS'; Group = '时机/判定（训练器参数）'; Kind = 'number'; Min = 0.000001; Quick = $false;
       Desc = 'Good 判定距离毫秒（默认 106.667）；空=不传参' }
    @{ Key = 'JUDGE_SCAN_PAD_MS'; Group = '时机/判定（训练器参数）'; Kind = 'number'; Min = 0.0; Quick = $false;
       Desc = 'original 扫描窗口附加余量毫秒（默认 0）；空=不传参' }

    @{ Key = 'MUSIC_VOLUME'; Group = '音量/玩法（训练器参数）'; Kind = 'number'; Min = 0.0; Max = 1.5; Quick = $false;
       Desc = '音乐音量 0..1.5；空=不传参，沿用游戏内设置' }
    @{ Key = 'SAMPLE_VOLUME'; Group = '音量/玩法（训练器参数）'; Kind = 'number'; Min = 0.0; Max = 1.5; Quick = $false;
       Desc = '按键/样本音量 0..1.5；空=不传参，沿用游戏内设置' }
    @{ Key = 'SPEED'; Group = '音量/玩法（训练器参数）'; Kind = 'number'; Min = 0.25; Max = 2.0; Quick = $false;
       Desc = '谱面播放速度 0.25..2.0；空=默认' }
    @{ Key = 'HAND_HINTS'; Group = '音量/玩法（训练器参数）'; Kind = 'bool'; Quick = $false;
       Desc = '是否显示按键/手位提示（1=传 --hand-hints，0/空=关闭）' }
    @{ Key = 'NO_AUDIO'; Group = '音量/玩法（训练器参数）'; Kind = 'bool'; Quick = $false;
       Desc = '禁用音频播放/时钟（1=传 --no-audio，0/空=正常音频）' }

    @{ Key = 'EXTRA_ARGS'; Group = '其他'; Kind = 'raw'; Quick = $false;
       Desc = '追加到 srplayer 命令行的原始参数（支持双引号；菜单级参数；训练器参数需写 --trainer-arg ...）' }
)

function Get-SrplayerSchema {
    return $script:SrplayerSchema
}

function Get-SrplayerMeta {
    param([string]$Key)
    foreach ($m in $script:SrplayerSchema) {
        if ($m['Key'] -eq $Key) { return $m }
    }
    return $null
}

function Get-SrplayerExamplePath {
    param([string]$Root)
    return (Join-Path $Root 'srplayer.env.example')
}

function Get-SrplayerEnvPath {
    param([string]$Root)
    $envFile = $env:SRPLAYER_ENV_FILE
    if (-not [string]::IsNullOrWhiteSpace($envFile)) {
        if ([System.IO.Path]::IsPathRooted($envFile)) {
            return [System.IO.Path]::GetFullPath($envFile)
        }
        return [System.IO.Path]::GetFullPath((Join-Path $Root $envFile))
    }
    return (Join-Path $Root 'srplayer.env')
}

function Read-SrplayerEnvFile {
    param([string]$Path)
    $values = [ordered]@{}
    if (-not (Test-Path -LiteralPath $Path -PathType Leaf)) {
        return $values
    }
    $lines = [System.IO.File]::ReadAllLines($Path, [System.Text.Encoding]::UTF8)
    foreach ($line in $lines) {
        $trimmed = $line.Trim()
        if ($trimmed.Length -eq 0 -or $trimmed.StartsWith('#')) { continue }
        $idx = $line.IndexOf('=')
        if ($idx -lt 1) { continue }
        $key = $line.Substring(0, $idx).Trim()
        if ($key -notmatch '^[A-Za-z_][A-Za-z0-9_]*$') { continue }
        $value = $line.Substring($idx + 1).Trim()
        if ($value.Length -ge 2 -and
            (($value[0] -eq '"' -and $value[$value.Length - 1] -eq '"') -or
             ($value[0] -eq "'" -and $value[$value.Length - 1] -eq "'"))) {
            $value = $value.Substring(1, $value.Length - 2)
        }
        $values[$key] = $value
    }
    return $values
}

function Get-SrplayerConfig {
    param(
        [string]$Root,
        [string]$EnvPath
    )
    $examplePath = Get-SrplayerExamplePath -Root $Root
    if (-not (Test-Path -LiteralPath $examplePath -PathType Leaf)) {
        throw "缺少默认配置模板: $examplePath"
    }
    if ([string]::IsNullOrWhiteSpace($EnvPath)) {
        $EnvPath = Get-SrplayerEnvPath -Root $Root
    }
    $defaults = Read-SrplayerEnvFile -Path $examplePath
    $current = Read-SrplayerEnvFile -Path $EnvPath
    $merged = [ordered]@{}
    foreach ($k in $defaults.Keys) {
        if ($current.Contains($k)) {
            $merged[$k] = $current[$k]
        } else {
            $merged[$k] = $defaults[$k]
        }
    }
    foreach ($k in $current.Keys) {
        if (-not $merged.Contains($k)) {
            $merged[$k] = $current[$k]
        }
    }
    foreach ($m in $script:SrplayerSchema) {
        $k = $m['Key']
        if (-not $merged.Contains($k)) { $merged[$k] = '' }
    }
    return $merged
}

function Write-SrplayerEnvFile {
    param(
        [string]$ExamplePath,
        [string]$EnvPath,
        [System.Collections.IDictionary]$Values
    )
    if (-not (Test-Path -LiteralPath $ExamplePath -PathType Leaf)) {
        throw "缺少默认配置模板: $ExamplePath"
    }
    $exampleFull = [System.IO.Path]::GetFullPath($ExamplePath)
    $envFull = [System.IO.Path]::GetFullPath($EnvPath)
    if ($exampleFull -ieq $envFull) {
        throw "拒绝覆盖模板文件: $EnvPath"
    }
    $lines = [System.IO.File]::ReadAllLines($ExamplePath, [System.Text.Encoding]::UTF8)
    if ($lines.Count -gt 0 -and $lines[0] -match '^#\s*srplayer\.env\.example') {
        $lines[0] = '# srplayer.env - srplayer 本地配置（由 srplayer.env.example 模板生成/更新）'
    }
    $out = New-Object 'System.Collections.Generic.List[string]'
    $written = @{}
    foreach ($line in $lines) {
        $m = [regex]::Match($line, '^([A-Za-z_][A-Za-z0-9_]*)=(.*)$')
        if ($m.Success) {
            $k = $m.Groups[1].Value
            if ($Values.Contains($k)) {
                $out.Add("$k=$($Values[$k])")
            } else {
                $out.Add($line)
            }
            $written[$k] = $true
        } else {
            $out.Add($line)
        }
    }
    $extras = @()
    foreach ($k in $Values.Keys) {
        if (-not $written.ContainsKey([string]$k)) {
            $extras += [string]$k
        }
    }
    if ($extras.Count -gt 0) {
        $out.Add('')
        $out.Add('# ---- 额外项（手动添加，脚本保留） ----')
        foreach ($k in $extras) {
            $out.Add("$k=$($Values[$k])")
        }
    }
    $text = [string]::Join("`r`n", $out) + "`r`n"
    $dir = Split-Path -Parent $envFull
    if ($dir -and -not (Test-Path -LiteralPath $dir)) {
        [void](New-Item -ItemType Directory -Path $dir -Force)
    }
    $encoding = New-Object System.Text.UTF8Encoding($false)
    [System.IO.File]::WriteAllText($envFull, $text, $encoding)
}

function Remove-SrplayerOuterQuotes {
    param([string]$Value)
    if ($null -eq $Value) { return '' }
    $v = $Value.Trim()
    while ($v.Length -ge 2 -and
           (($v[0] -eq '"' -and $v[$v.Length - 1] -eq '"') -or
            ($v[0] -eq "'" -and $v[$v.Length - 1] -eq "'"))) {
        $v = $v.Substring(1, $v.Length - 2).Trim()
    }
    return $v
}

function Resolve-SrplayerPath {
    param(
        [string]$Root,
        [string]$Value
    )
    if ([string]::IsNullOrWhiteSpace($Value)) { return '' }
    $v = Remove-SrplayerOuterQuotes $Value
    if ([System.IO.Path]::IsPathRooted($v)) {
        return [System.IO.Path]::GetFullPath($v)
    }
    return [System.IO.Path]::GetFullPath((Join-Path $Root $v))
}

function Get-SrplayerDisplayPath {
    param(
        [string]$Root,
        [string]$FullPath
    )
    if ([string]::IsNullOrWhiteSpace($FullPath)) { return '' }
    $full = [System.IO.Path]::GetFullPath($FullPath)
    $rootFull = [System.IO.Path]::GetFullPath($Root).TrimEnd('\', '/')
    $prefix = $rootFull + '\'
    if ($full.StartsWith($prefix, [System.StringComparison]::OrdinalIgnoreCase)) {
        return $full.Substring($prefix.Length)
    }
    if ($full.TrimEnd('\', '/') -ieq $rootFull) { return '.' }
    return $full
}

function ConvertTo-SrplayerBool {
    param([string]$Value)
    if ($null -eq $Value) { return $false }
    $v = $Value.Trim().ToLowerInvariant()
    return ($v -eq '1' -or $v -eq 'true' -or $v -eq 'yes' -or $v -eq 'on' -or $v -eq 'y')
}

function Resolve-SrplayerExe {
    param(
        [string]$Root,
        [System.Collections.IDictionary]$Config,
        [string]$Key,
        [string]$ExeName
    )
    $configured = ([string]$Config[$Key]).Trim()
    if ($configured -ne '' -and $configured.ToLowerInvariant() -ne 'auto') {
        $explicit = Resolve-SrplayerPath -Root $Root -Value $configured
        if (Test-Path -LiteralPath $explicit -PathType Leaf) { return $explicit }
        throw "配置的 $Key 不存在: $explicit"
    }
    $layout = ([string]$Config['LAYOUT']).Trim().ToLowerInvariant()
    if ($layout -eq '') { $layout = 'auto' }
    if ($layout -ne 'auto' -and $layout -ne 'dev' -and $layout -ne 'release') {
        throw "未知 LAYOUT 值: $layout（可选 auto/dev/release）"
    }
    $buildDir = ([string]$Config['BUILD_DIR']).Trim()
    if ($buildDir -eq '') { $buildDir = 'build-cmake' }
    $buildConfig = ([string]$Config['BUILD_CONFIG']).Trim()
    if ($buildConfig -eq '') { $buildConfig = 'Release' }
    $candidates = @()
    if ($layout -eq 'auto' -or $layout -eq 'dev') {
        $candidates += (Join-Path $Root (Join-Path $buildDir (Join-Path $buildConfig $ExeName)))
        $alt = Join-Path $Root (Join-Path 'build' (Join-Path $buildConfig $ExeName))
        if ($candidates -notcontains $alt) { $candidates += $alt }
        $candidates += (Join-Path $Root (Join-Path $buildDir $ExeName))
        $candidates += (Join-Path $Root (Join-Path 'build' $ExeName))
    }
    if ($layout -eq 'auto' -or $layout -eq 'release') {
        $candidates += (Join-Path $Root $ExeName)
    }
    foreach ($c in $candidates) {
        if (Test-Path -LiteralPath $c -PathType Leaf) {
            return [System.IO.Path]::GetFullPath($c)
        }
    }
    $lines = @()
    foreach ($c in $candidates) { $lines += ("  - " + $c) }
    throw ("未找到 $ExeName（$Key）。已尝试：`r`n" + ($lines -join "`r`n") + "`r`n" +
           "开发目录请先运行 .\srplayer_build.bat；发布目录请确认 exe 位于脚本所在目录，或在 srplayer.env 中显式设置 $Key。")
}

function Resolve-SrplayerUiPack {
    param(
        [string]$Root,
        [System.Collections.IDictionary]$Config
    )
    $value = ([string]$Config['UI_PACK']).Trim()
    if ($value -eq '') {
        return @{ Configured = ''; FullPath = ''; Arg = ''; Specified = $false }
    }
    $value = Remove-SrplayerOuterQuotes $value
    if ($value -eq '') {
        return @{ Configured = ''; FullPath = ''; Arg = ''; Specified = $false }
    }
    if ($value -notmatch '[\\/]' -and $value -notmatch '^\.+$') {
        $full = [System.IO.Path]::GetFullPath((Join-Path (Join-Path $Root 'assets\ui') $value))
        $arg = 'assets\ui\' + $value
    } else {
        $full = Resolve-SrplayerPath -Root $Root -Value $value
        $arg = Get-SrplayerDisplayPath -Root $Root -FullPath $full
    }
    return @{ Configured = $value; FullPath = $full; Arg = $arg; Specified = $true }
}

function Find-SrplayerGameDir {
    param(
        [string]$Root,
        [System.Collections.IDictionary]$Config
    )
    $candidates = @()
    $configured = ([string]$Config['GAME_DIR']).Trim()
    if ($configured -ne '') {
        $candidates += (Resolve-SrplayerPath -Root $Root -Value $configured)
    }
    $parentDir = [System.IO.Path]::GetFullPath((Join-Path (Split-Path $Root -Parent) 'Symphonic Rain'))
    if ($candidates -notcontains $parentDir) { $candidates += $parentDir }
    $legacyDir = [System.IO.Path]::GetFullPath((Join-Path $Root 'archive\Symphonic Rain'))
    if ($candidates -notcontains $legacyDir) { $candidates += $legacyDir }
    foreach ($c in $candidates) {
        if ($c -and (Test-Path -LiteralPath (Join-Path $c 'Game.pak') -PathType Leaf)) {
            return @{ Found = $true; Path = $c; Checked = $candidates }
        }
    }
    return @{ Found = $false; Path = ''; Checked = $candidates }
}

function Resolve-SrplayerGameDir {
    param(
        [string]$Root,
        [string]$EnvPath,
        [System.Collections.IDictionary]$Config,
        [switch]$NoPrompt,
        [switch]$Persist
    )
    $found = Find-SrplayerGameDir -Root $Root -Config $Config
    if ($found.Found) { return $found.Path }
    if ($NoPrompt) { return $null }
    Write-Host "未找到原版游戏目录（需包含 Game.pak）。已尝试："
    foreach ($c in $found.Checked) { Write-Host "  - $c" }
    while ($true) {
        $entry = Read-Host '请输入原版游戏目录（可拖入/粘贴，留空取消）'
        if ($null -eq $entry) { return $null }
        $entry = Remove-SrplayerOuterQuotes ([string]$entry)
        if ($entry -eq '') { return $null }
        $full = Resolve-SrplayerPath -Root $Root -Value $entry
        if (Test-Path -LiteralPath (Join-Path $full 'Game.pak') -PathType Leaf) {
            if ($Persist) {
                $stored = Get-SrplayerDisplayPath -Root $Root -FullPath $full
                $values = Get-SrplayerConfig -Root $Root -EnvPath $EnvPath
                $values['GAME_DIR'] = $stored
                Write-SrplayerEnvFile -ExamplePath (Get-SrplayerExamplePath -Root $Root) -EnvPath $EnvPath -Values $values
                Write-Host "已保存 GAME_DIR=$stored 到 $EnvPath"
            }
            return $full
        }
        Write-Host "该目录下没有 Game.pak: $full，请重试。" -ForegroundColor Yellow
    }
}

function Split-SrplayerArgs {
    param([string]$Text)
    $result = New-Object 'System.Collections.Generic.List[string]'
    if ([string]::IsNullOrWhiteSpace($Text)) {
        return ,$result.ToArray()
    }
    $matches = [regex]::Matches($Text, '(?:"([^"]*)"|''([^'']*)''|([^\s"'']+))')
    foreach ($m in $matches) {
        if ($m.Groups[1].Success) {
            $result.Add($m.Groups[1].Value)
        } elseif ($m.Groups[2].Success) {
            $result.Add($m.Groups[2].Value)
        } else {
            $result.Add($m.Groups[3].Value)
        }
    }
    return ,$result.ToArray()
}

function Format-SrplayerArg {
    param([string]$Arg)
    if ($null -eq $Arg) { return '""' }
    if ($Arg.Length -eq 0) { return '""' }
    if ($Arg -match '[\s"]') {
        return '"' + ($Arg -replace '"', '\"') + '"'
    }
    return $Arg
}

function Convert-SrplayerConfigValue {
    param(
        [hashtable]$Meta,
        [string]$Value
    )
    $kind = $Meta['Kind']
    $v = ''
    if ($null -ne $Value) { $v = $Value.Trim() }
    if ($kind -eq 'path' -or $kind -eq 'exe' -or $kind -eq 'ui' -or $kind -eq 'dir') {
        $v = Remove-SrplayerOuterQuotes $v
    }
    if ($v -match "[`r`n]") { throw '值不能包含换行' }
    if ($v -eq '') {
        if ($kind -eq 'windowsize' -or $kind -eq 'number' -or $kind -eq 'choice' -or
            $kind -eq 'bool' -or $kind -eq 'tri' -or $kind -eq 'raw' -or
            $kind -eq 'string' -or $kind -eq 'path' -or $kind -eq 'exe' -or
            $kind -eq 'ui' -or $kind -eq 'dir') {
            return ''
        }
    }
    switch ($kind) {
        'choice' {
            foreach ($c in $Meta['Choices']) {
                if ($c -ieq $v) { return $c }
            }
            throw ("无效取值 '$v'；可选：" + ($Meta['Choices'] -join ' / ') + '（或留空）')
        }
        'bool' {
            $low = $v.ToLowerInvariant()
            if ($low -eq '1' -or $low -eq 'true' -or $low -eq 'yes' -or $low -eq 'on') { return '1' }
            if ($low -eq '0' -or $low -eq 'false' -or $low -eq 'no' -or $low -eq 'off') { return '0' }
            throw '请输入 1 或 0（也可留空）'
        }
        'tri' {
            $low = $v.ToLowerInvariant()
            if ($low -eq '1' -or $low -eq 'true' -or $low -eq 'yes' -or $low -eq 'on') { return '1' }
            if ($low -eq '0' -or $low -eq 'false' -or $low -eq 'no' -or $low -eq 'off') { return '0' }
            throw '请输入 1、0 或留空'
        }
        'number' {
            $d = 0.0
            $ok = [double]::TryParse($v, [System.Globalization.NumberStyles]::Float,
                [System.Globalization.CultureInfo]::InvariantCulture, [ref]$d)
            if (-not $ok -or [double]::IsNaN($d) -or [double]::IsInfinity($d)) {
                throw '请输入有效数字（或留空）'
            }
            if ($Meta.ContainsKey('Min') -and $null -ne $Meta['Min'] -and $d -lt [double]$Meta['Min']) {
                throw "数值必须 >= $($Meta['Min'])"
            }
            if ($Meta.ContainsKey('Max') -and $null -ne $Meta['Max'] -and $d -gt [double]$Meta['Max']) {
                throw "数值必须 <= $($Meta['Max'])"
            }
            return $v
        }
        'windowsize' {
            if ($v -notmatch '^[1-9][0-9]*[xX][1-9][0-9]*$') {
                throw '格式应为 WxH，例如 1280x720（或留空）'
            }
            return ($v -replace 'X', 'x')
        }
        'raw' {
            if ($v -match "[`r`n]") { throw '值不能包含换行' }
            if (([regex]::Matches($v, '"')).Count % 2 -ne 0) { throw '双引号未配对' }
            return $v
        }
        default {
            if ($v -match "[`r`n]") { throw '值不能包含换行' }
            return $v
        }
    }
}

function Format-SrplayerValue {
    param([string]$Value)
    if ($null -eq $Value -or $Value.Trim() -eq '') { return '(空/未设置)' }
    return $Value
}
