param(
    [string]$ArchiveRoot = '',
    [string]$TargetRoot = '',
    [switch]$ToolsOnly,
    [switch]$RuntimeOnly,
    [switch]$SoundOnly
)

$ErrorActionPreference = 'Stop'
$Win31Root = Split-Path -Parent $PSScriptRoot
$RepoRoot = Split-Path -Parent (Split-Path -Parent $Win31Root)
if (-not $ArchiveRoot) { $ArchiveRoot = Join-Path $RepoRoot 'archive\win31_deps' }
if (-not $TargetRoot) { $TargetRoot = $RepoRoot }
$ArchiveRoot = (Resolve-Path -LiteralPath $ArchiveRoot).Path

function Find-7z {
    foreach ($p in @('C:\Program Files\7-Zip\7z.exe',
                     'C:\Program Files (x86)\7-Zip\7z.exe')) {
        if (Test-Path -LiteralPath $p) { return $p }
    }
    $cmd = Get-Command 7z -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }
    throw '7-Zip (7z.exe) not found; install 7-Zip or add it to PATH.'
}
$Seven = Find-7z

function Verify-Checksums {
    param([string]$Root)
    $sums = Join-Path $Root 'SHA256SUMS.txt'
    if (-not (Test-Path -LiteralPath $sums)) {
        Write-Host 'SHA256SUMS.txt missing; skip checksum verification'
        return
    }
    $count = 0
    foreach ($line in Get-Content -LiteralPath $sums) {
        if (-not $line.Trim()) { continue }
        if ($line -notmatch '^([0-9a-fA-F]{64})\s+\*?(.+)$') { continue }
        $expected = $Matches[1].ToLower()
        $rel = $Matches[2].Trim()
        $file = Join-Path $Root ($rel -replace '/', '\')
        if (-not (Test-Path -LiteralPath $file)) {
            throw "checksum file missing: $file"
        }
        $actual = (Get-FileHash -LiteralPath $file -Algorithm SHA256).Hash.ToLower()
        if ($actual -ne $expected) {
            throw "checksum mismatch for $rel`nexpected $expected`nactual   $actual"
        }
        $count++
    }
    Write-Host ("checksums verified: {0} files" -f $count)
}

function Extract-Archive {
    param([string]$Archive, [string]$OutDir)
    if (-not (Test-Path -LiteralPath $Archive)) {
        throw "archive missing: $Archive"
    }
    New-Item -ItemType Directory -Force -Path $OutDir | Out-Null
    & $Seven x -y -bd "-o$OutDir" $Archive | Out-Null
    if ($LASTEXITCODE -ne 0) { throw "7-Zip extraction failed: $Archive" }
}

Verify-Checksums -Root $ArchiveRoot

$doAll = -not ($ToolsOnly -or $RuntimeOnly -or $SoundOnly)
$doTools = $doAll -or $ToolsOnly
$doRuntime = $doAll -or $RuntimeOnly
$doSound = $doAll -or $SoundOnly

$LocalRoot = Join-Path $TargetRoot 'local'
if ($doTools) {
    $watcomDir = Join-Path $LocalRoot 'tools\watcom'
    if (Test-Path -LiteralPath (Join-Path $watcomDir 'binnt64\wcl.exe')) {
        Write-Host "skip watcom (already present): $watcomDir"
    } else {
        Write-Host "extract Open Watcom -> $watcomDir"
        Extract-Archive -Archive (Join-Path $ArchiveRoot 'tools\open-watcom-2_0-c-win-x64.exe') -OutDir $watcomDir
    }
    $dosboxDir = Join-Path $LocalRoot 'tools\dosbox-x'
    if (Test-Path -LiteralPath (Join-Path $dosboxDir 'bin\x64\Release\dosbox-x.exe')) {
        Write-Host "skip dosbox-x (already present): $dosboxDir"
    } else {
        Write-Host "extract DOSBox-X -> $dosboxDir"
        Extract-Archive -Archive (Join-Path $ArchiveRoot 'tools\dosbox-x.zip') -OutDir $dosboxDir
    }
}
if ($doRuntime) {
    $win31Dir = Join-Path $LocalRoot 'win31'
    if (Test-Path -LiteralPath (Join-Path $win31Dir 'c\WINDOWS\WIN.COM')) {
        Write-Host "skip Win3.1 runtime (already present): $win31Dir\c"
    } else {
        Write-Host "extract Win3.1 runtime snapshot -> $win31Dir"
        Extract-Archive -Archive (Join-Path $ArchiveRoot 'runtime\win31-c.7z') -OutDir $win31Dir
    }
}
if ($doSound) {
    $soundDir = Join-Path $LocalRoot 'win31\snddrv'
    if (Test-Path -LiteralPath (Join-Path $soundDir 'SB31')) {
        Write-Host "skip sound drivers (already present): $soundDir"
    } else {
        Write-Host "extract Sound Blaster drivers -> $soundDir"
        Extract-Archive -Archive (Join-Path $ArchiveRoot 'sound\sound_blaster_windows_3.1_drivers.zip') -OutDir $soundDir
    }
}
Write-Host 'restore_deps completed (offline, no network used)'
