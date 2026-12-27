param(
    [string]$Song = 'data\songs\demo',
    [string]$WatcomDir = '',
    [double]$MaxSeconds = 60,
    [string]$UiDir = '',
    [switch]$NoAudio
)

$ErrorActionPreference = 'Stop'
$Win31Root = Split-Path -Parent $PSScriptRoot
$RepoRoot = Split-Path -Parent (Split-Path -Parent $Win31Root)
$OutRoot = Join-Path $RepoRoot 'out\win31'
$PackDir = Join-Path $OutRoot 'pack'
$DeployDir = Join-Path $OutRoot 'deploy'
$BuildDir = Join-Path $OutRoot 'build'

$songPath = $Song
if (-not [System.IO.Path]::IsPathRooted($songPath)) {
    $songPath = Join-Path $RepoRoot $songPath
}
if (-not (Test-Path -LiteralPath $songPath)) {
    throw "song package not found: $songPath"
}

$importer = Join-Path $Win31Root 'importer\win31_import.py'
$importArgs = @($importer, '--song', $songPath, '--out', $PackDir,
                '--max-seconds', $MaxSeconds)
if ($UiDir) {
    $uiPath = $UiDir
    if (-not [System.IO.Path]::IsPathRooted($uiPath)) {
        $uiPath = Join-Path $RepoRoot $uiPath
    }
    if (Test-Path -LiteralPath $uiPath) { $importArgs += @('--ui-dir', $uiPath) }
}
if ($NoAudio) { $importArgs += '--no-audio' }
& python @importArgs
if ($LASTEXITCODE -ne 0) { throw 'importer failed' }

$buildArgs = @{ OutDir = $BuildDir }
if ($WatcomDir) { $buildArgs['WatcomDir'] = $WatcomDir }
& (Join-Path $Win31Root 'build\build.ps1') @buildArgs
if ($LASTEXITCODE -ne 0) { throw 'build failed' }

New-Item -ItemType Directory -Force -Path $DeployDir | Out-Null
Get-ChildItem -LiteralPath $DeployDir -File -ErrorAction SilentlyContinue |
    Where-Object { $_.Name -match '^(SR\.EXE|PACK\.INI|CHART\.TXT|BG\.DAT|BOTTOM\.DAT|NOTE\.DAT|CLEF\.DAT|LAMP\.DAT|CG\.SCR|CG[0-9][0-9]\.DAT|AUDIO\.WAV|SR\.LOG)$' } |
    Remove-Item -Force
Copy-Item -LiteralPath (Join-Path $BuildDir 'SR.EXE') -Destination $DeployDir -Force
Get-ChildItem -LiteralPath $PackDir -File | Copy-Item -Destination $DeployDir -Force
Write-Host ("staged Win3.1 package at {0}" -f $DeployDir)
Get-ChildItem -LiteralPath $DeployDir | Select-Object Name, Length | Format-Table -AutoSize
