param(
    [string]$SongsDir = '..\..\..\data\songs',
    [string]$UiDir = '..\..\..\assets\ui\original',
    [string]$Only = '',
    [double]$MaxSeconds = 0,
    [string]$WatcomDir = '',
    [string]$LibraryDir = '',
    [string]$DeployDir = ''
)

$ErrorActionPreference = 'Stop'
$Win31Root = Split-Path -Parent $PSScriptRoot
$RepoRoot = Split-Path -Parent (Split-Path -Parent $Win31Root)
$OutRoot = Join-Path $RepoRoot 'out\win31'
if (-not $LibraryDir) { $LibraryDir = Join-Path $OutRoot 'library' }
if (-not $DeployDir) { $DeployDir = Join-Path $OutRoot 'deploy' }
$BuildDir = Join-Path $OutRoot 'build'

$songsPath = $SongsDir
if (-not [System.IO.Path]::IsPathRooted($songsPath)) {
    $cand = Join-Path $RepoRoot $songsPath
    if (Test-Path -LiteralPath $cand) { $songsPath = $cand }
}
$uiPath = $UiDir
if ($uiPath -and -not [System.IO.Path]::IsPathRooted($uiPath)) {
    $cand = Join-Path $RepoRoot $uiPath
    if (Test-Path -LiteralPath $cand) { $uiPath = $cand }
}

$libArgs = @((Join-Path $Win31Root 'importer\build_library.py'),
             '--songs-dir', $songsPath, '--out', $LibraryDir,
             '--max-seconds', $MaxSeconds)
if ($uiPath -and (Test-Path -LiteralPath $uiPath)) {
    $libArgs += @('--ui-dir', $uiPath)
}
if ($Only) { $libArgs += @('--only', $Only) }
& python @libArgs
if ($LASTEXITCODE -ne 0) { throw 'library importer failed' }

$buildArgs = @{ OutDir = $BuildDir }
if ($WatcomDir) { $buildArgs['WatcomDir'] = $WatcomDir }
& (Join-Path $Win31Root 'build\build.ps1') @buildArgs
if ($LASTEXITCODE -ne 0) { throw 'build failed' }

New-Item -ItemType Directory -Force -Path $DeployDir | Out-Null
Get-ChildItem -LiteralPath $DeployDir -Force -ErrorAction SilentlyContinue |
    Remove-Item -Recurse -Force
Copy-Item -LiteralPath (Join-Path $BuildDir 'SR.EXE') -Destination $DeployDir -Force
Copy-Item -LiteralPath (Join-Path $LibraryDir 'LIBRARY.INI') -Destination $DeployDir -Force
Copy-Item -LiteralPath (Join-Path $LibraryDir 'SONGS') -Destination $DeployDir -Recurse -Force
Write-Host ("staged Win3.1 library at {0}" -f $DeployDir)
Write-Host ("songs: {0}" -f (Get-ChildItem -LiteralPath (Join-Path $DeployDir 'SONGS') -Directory).Count)
Get-ChildItem -LiteralPath $DeployDir | Select-Object Name, Length | Format-Table -AutoSize
