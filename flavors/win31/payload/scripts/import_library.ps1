param(
    [Parameter(Mandatory = $true)][string]$SongsDir,
    [string]$UiDir = '',
    [string]$OutDir = '',
    [double]$MaxSeconds = 0,
    [string]$Python = 'python'
)

$ErrorActionPreference = 'Stop'
$RelRoot = Split-Path -Parent $PSScriptRoot
if (-not $OutDir) { $OutDir = Join-Path $RelRoot 'deploy' }
$OutDir = [System.IO.Path]::GetFullPath($OutDir)
$SongsDir = [System.IO.Path]::GetFullPath($SongsDir)
if (-not (Test-Path -LiteralPath $SongsDir)) { throw "SongsDir not found: $SongsDir" }
$importer = Join-Path $RelRoot 'importer\build_library.py'
$exe = Join-Path $RelRoot 'SR.EXE'
if (-not (Test-Path -LiteralPath $exe)) { throw "SR.EXE missing in release package: $exe" }

$argsList = @($importer, '--songs-dir', $SongsDir, '--out', $OutDir,
              '--max-seconds', $MaxSeconds)
if ($UiDir) {
    $UiDir = [System.IO.Path]::GetFullPath($UiDir)
    if (Test-Path -LiteralPath $UiDir) { $argsList += @('--ui-dir', $UiDir) }
}
& $Python @argsList
if ($LASTEXITCODE -ne 0) { throw 'library import failed' }
New-Item -ItemType Directory -Force -Path $OutDir | Out-Null
Copy-Item -LiteralPath $exe -Destination (Join-Path $OutDir 'SR.EXE') -Force
Write-Host ("imported library -> {0}" -f $OutDir)
Write-Host ("songs: {0}" -f (Get-ChildItem -LiteralPath (Join-Path $OutDir 'SONGS') -Directory).Count)
