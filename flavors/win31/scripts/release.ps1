param(
    [switch]$SkipBuild,
    [switch]$Zip,
    [string]$OutDir = '',
    [string]$WatcomDir = ''
)

$ErrorActionPreference = 'Stop'
$Win31Root = Split-Path -Parent $PSScriptRoot
$RepoRoot = Split-Path -Parent (Split-Path -Parent $Win31Root)
if (-not $OutDir) { $OutDir = Join-Path $RepoRoot 'release\win31' }
$OutDir = [System.IO.Path]::GetFullPath($OutDir)
$PayloadRoot = Join-Path $Win31Root 'payload'

# 1. Build (or reuse) precompiled SR.EXE.
if (-not $SkipBuild) {
    & (Join-Path $Win31Root 'build\build.ps1') -WatcomDir $WatcomDir
    if ($LASTEXITCODE -ne 0) { throw 'build failed' }
}
$exeSrc = Join-Path $RepoRoot 'out\win31\build\SR.EXE'
if (-not (Test-Path -LiteralPath $exeSrc)) {
    throw "SR.EXE not found: $exeSrc. Build first or skip -SkipBuild."
}
$exeBytes = [System.IO.File]::ReadAllBytes($exeSrc)
if ($exeBytes.Length -lt 0x40 -or $exeBytes[0] -ne 0x4D -or $exeBytes[1] -ne 0x5A) {
    throw 'SR.EXE is not an MZ executable'
}
$neOff = [BitConverter]::ToInt32($exeBytes, 0x3C)
if ($neOff -lt 0 -or $neOff + 4 -gt $exeBytes.Length -or
    $exeBytes[$neOff] -ne 0x4E -or $exeBytes[$neOff + 1] -ne 0x45) {
    throw 'SR.EXE is not a Win16 NE executable'
}

# 2. Recreate output directory.
if (Test-Path -LiteralPath $OutDir) {
    Remove-Item -LiteralPath $OutDir -Recurse -Force
}
New-Item -ItemType Directory -Force -Path $OutDir | Out-Null

function Copy-Into {
    param([string]$Source, [string]$RelativeDest)
    if (-not (Test-Path -LiteralPath $Source)) {
        throw "release input missing: $Source"
    }
    $dest = Join-Path $OutDir $RelativeDest
    $destDir = Split-Path -Parent $dest
    if ($destDir) { New-Item -ItemType Directory -Force -Path $destDir | Out-Null }
    if (Test-Path -LiteralPath $Source -PathType Container) {
        Copy-Item -LiteralPath $Source -Destination $dest -Recurse -Force
    } else {
        Copy-Item -LiteralPath $Source -Destination $dest -Force
    }
}

# 3. Whitelist copy: no original assets, mirrors, or local tools.
Copy-Into -Source $exeSrc -RelativeDest 'SR.EXE'
Copy-Into -Source (Join-Path $PayloadRoot 'README.md') -RelativeDest 'README.md'
Copy-Into -Source (Join-Path $RepoRoot 'LICENSE') -RelativeDest 'LICENSE'

foreach ($name in @('win31_import.py', 'win31_ui_import.py', 'win31_cg_style.py', 'build_library.py')) {
    Copy-Into -Source (Join-Path $Win31Root "importer\$name") -RelativeDest "importer\$name"
}
Copy-Into -Source (Join-Path $Win31Root 'importer\presets') -RelativeDest 'importer\presets'
foreach ($name in @('art_style.py', 'check_library.py')) {
    Copy-Into -Source (Join-Path $Win31Root "tools\$name") -RelativeDest "tools\$name"
}
foreach ($name in @('import_library.ps1', 'import_song.ps1', 'run.ps1', 'run_dosboxx.ps1')) {
    Copy-Into -Source (Join-Path $PayloadRoot "scripts\$name") -RelativeDest "scripts\$name"
}
Copy-Into -Source (Join-Path $PayloadRoot 'runtime\dosbox-x.conf.template') -RelativeDest 'runtime\dosbox-x.conf.template'

# Drop any Python caches that may have been copied with presets/scripts.
Get-ChildItem -LiteralPath $OutDir -Recurse -Force -Directory -Filter '__pycache__' -ErrorAction SilentlyContinue |
    Remove-Item -Recurse -Force

# 4. Scan output for forbidden original resources / local dependencies.
$forbiddenDirs = @('SONGS', 'local', 'out', 'archive', 'build', 'assets', 'data')
$allowedExt = @('.exe', '.md', '.txt', '.py', '.json', '.ps1', '.template', '')
$forbiddenExt = @('.dat', '.wav', '.ogg', '.mp3', '.png', '.jpg', '.jpeg', '.bmp',
                   '.gif', '.img', '.iso', '.7z', '.zip', '.drv', '.386', '.ini')
$allFiles = Get-ChildItem -LiteralPath $OutDir -Recurse -File -Force
$violations = @()
foreach ($f in $allFiles) {
    $rel = $f.FullName.Substring($OutDir.Length).TrimStart('\')
    $ext = $f.Extension.ToLowerInvariant()
    if ($rel -ieq 'SR.EXE') {
        if ($f.Length -ne $exeBytes.Length) { $violations += "SR.EXE size mismatch: $rel" }
        continue
    }
    $top = ($rel -split '\\')[0]
    if ($forbiddenDirs -contains $top) { $violations += "forbidden dir $top ($rel)" }
    if ($forbiddenExt -contains $ext) { $violations += "forbidden extension $ext ($rel)" }
    if ($f.Name -match 'CG\d*\.DAT$' -or $f.Name -in @('PACK.INI', 'LIBRARY.INI', 'CHART.TXT')) {
        $violations += "forbidden resource $rel"
    }
    if ($allowedExt -notcontains $ext) { $violations += "unexpected extension $ext ($rel)" }
}
if ($violations.Count -gt 0) {
    $violations | ForEach-Object { Write-Host "RELEASE VIOLATION: $_" }
    throw 'release payload contains forbidden files'
}

# 5. SHA256SUMS.
$sums = @()
foreach ($f in (Get-ChildItem -LiteralPath $OutDir -Recurse -File -Force | Sort-Object FullName)) {
    $rel = $f.FullName.Substring($OutDir.Length).TrimStart('\') -replace '\\', '/'
    if ($rel -eq 'SHA256SUMS.txt') { continue }
    $hash = (Get-FileHash -LiteralPath $f.FullName -Algorithm SHA256).Hash.ToLower()
    $sums += "$hash  $rel"
}
$sums | Set-Content -LiteralPath (Join-Path $OutDir 'SHA256SUMS.txt') -Encoding ASCII

# 6. Optional zip.
$zipPath = ''
if ($Zip) {
    $sha = 'nogit'
    try {
        $sha = (& git -C $RepoRoot rev-parse --short HEAD 2>$null)
        if ($LASTEXITCODE -ne 0 -or -not $sha) { $sha = 'nogit' } else { $sha = $sha.Trim() }
    } catch { $sha = 'nogit' }
    $releaseRoot = Split-Path -Parent $OutDir
    New-Item -ItemType Directory -Force -Path $releaseRoot | Out-Null
    $zipPath = Join-Path $releaseRoot ("srplayer-win31-{0}.zip" -f $sha)
    if (Test-Path -LiteralPath $zipPath) { Remove-Item -LiteralPath $zipPath -Force }
    Compress-Archive -Path (Join-Path $OutDir '*') -DestinationPath $zipPath -CompressionLevel Optimal
}

$total = ($allFiles | Measure-Object -Property Length -Sum).Sum
Write-Host ("release payload: {0}" -f $OutDir)
Write-Host ("files={0} bytes={1} NE=ok" -f $allFiles.Count, $total)
if ($zipPath) {
    $z = Get-Item -LiteralPath $zipPath
    Write-Host ("zip: {0} ({1} bytes)" -f $z.FullName, $z.Length)
}
Get-ChildItem -LiteralPath $OutDir -Recurse -File -Force |
    ForEach-Object { $_.FullName.Substring($OutDir.Length + 1) } |
    Sort-Object
